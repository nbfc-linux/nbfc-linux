#include "service_control.h"

#include <errno.h>  // errno, ENOENT
#include <stdio.h>  // snprintf
#include <stdlib.h> // exit, system, WEXITSTATUS
#include <string.h> // strerror, strcspn, memset
#include <signal.h> // kill, SIGINT
#include <unistd.h> // unlink
#include <limits.h> // INT_MAX

#include <sys/socket.h> // connect, socket
#include <sys/un.h>     // sockaddr_un

#include "../sleep.h"
#include "../nbfc.h"
#include "../log.h"
#include "../memory.h"
#include "../parse_number.h"
#include "../file_utils.h"
#include "../protocol.h"
#include "../nxjson_utils.h"
#include "../service_config.h"

pid_t Service_GetPID(void) {
  const char* err;
  char buf[32];
  if (! File_Read(buf, sizeof(buf), NBFC_PID_FILE).ok) {
    if (errno == ENOENT)
      return -1;
    else {
      err = strerror(errno);
      goto error;
    }
  }

  // trim the newline
  buf[strcspn(buf, "\n")] = '\0';

  pid_t pid = (pid_t) parse_number(buf, 2, INT_MAX, &err);
  if (err) {
error:
    Log_Error("Failed to read the pid file: " NBFC_PID_FILE ": %s", err);
    exit(NBFC_EXIT_FAILURE);
  }

  return pid;
}

Error Client_Communicate(const nx_json* in, char** buf, const nx_json** out) {
  int sock;
  struct sockaddr_un serv_addr;
  Error e = err_success();

  sock = socket(AF_UNIX, SOCK_STREAM, 0);
  if (sock < 0)
    return err_stdlib("socket()");

  memset(&serv_addr, 0, sizeof(serv_addr));
  serv_addr.sun_family = AF_UNIX;
  snprintf(serv_addr.sun_path, sizeof(serv_addr.sun_path), "%s", NBFC_SOCKET_PATH);

  if (connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
    e = err_string(NBFC_SOCKET_PATH);
    e = err_chain_stdlib(e, "connect()");
    goto error;
  }

  e = Protocol_SendJson(sock, in);
  if (e)
    goto error;

  e = Protocol_ReceiveJson(sock, buf, out);
  if (e)
    goto error;

error:
  close(sock);
  return e;
}

void ServiceConfig_Load(ServiceConfig* service_config) {
  if (! File_Exists(NBFC_SERVICE_CONFIG)) {
    memset(service_config, 0, sizeof(ServiceConfig)); // Clear values
    return;
  }

  char buf[NBFC_MAX_FILE_SIZE];
  const nx_json* js = NULL;
  Error e = nx_json_parse_file(&js, buf, sizeof(buf), NBFC_SERVICE_CONFIG);
  if (e)
    goto error;

  e = ServiceConfig_FromJson(service_config, js);
  nx_json_free(js);

  if (e) {
error:
    e = err_chain_string(e, NBFC_SERVICE_CONFIG);
    e_die();
  }
}

Error ServiceInfo_TryLoadJson(char** buf, const nx_json** out) {
  Error e;
  nx_json root = {0};
  nx_json* in = create_json_object(NULL, &root);
  create_json_string("Command", in, "status");
  e = Client_Communicate(in, buf, out);
  nx_json_free(in);
  return e;
}

Error ServiceInfo_TryLoad(ServiceInfo* service_info) {
  Error e;
  char* buf = NULL;
  const nx_json* out = NULL;

  e = ServiceInfo_TryLoadJson(&buf, &out);
  if (e) {
    goto error;
  }

  if (out->type != NX_JSON_OBJECT) {
    e = err_string("Not a JSON object");
    goto error;
  }

  const nx_json* err = nx_json_get(out, "Error");
  if (err) {
    if (err->type != NX_JSON_STRING) {
      e = err_string("'Error' is not a string");
      goto error;
    }

    e = err_string(err->val.text);
    goto error;
  }

  e = ServiceInfo_FromJson(service_info, out);
  if (e)
    goto error;

  e = ServiceInfo_ValidateFields(service_info);
  if (e)
    goto error;

  for_each_array(FanInfo*, f, service_info->Fans) {
    e = FanInfo_ValidateFields(f);
    if (e)
      goto error;
  }

error:
  nx_json_free(out);
  Mem_Free(buf);

  return e;
}

void ServiceInfo_Free(ServiceInfo* service_info) {
  Mem_Free((char*) service_info->SelectedConfigId);

  for_each_array(FanInfo*, fan, service_info->Fans) {
    Mem_Free((char*) fan->Name);
  }
  Mem_Free(service_info->Fans.data);

  memset(service_info, 0, sizeof(*service_info));
}

void Service_LoadAllConfigFiles(ServiceConfig* service_config, ModelConfig* model_config) {
  Error e;
  Trace trace = {0};
  char path[PATH_MAX];

  e = ServiceConfig_FromFile(service_config, NBFC_SERVICE_CONFIG);
  if (e) {
    Log_Error("%s", err_print_all(e));
    Log_Error("This command needs a valid and configured `%s`", NBFC_SERVICE_CONFIG);
    exit(NBFC_EXIT_FAILURE);
  }

  e = ModelConfig_FindAndLoad(model_config, path, service_config->SelectedConfigId);
  if (e) {
    Log_Error("%s", err_print_all(e));
    Log_Error("This command needs a valid model configuration (%s)", path);
    exit(NBFC_EXIT_FAILURE);
  }

  Trace_Push(&trace, "%s", path);
  e = ModelConfig_Validate(&trace, model_config);
  if (e) {
    Log_Error("%s: %s", trace.buf, err_print_all(e));
    Log_Error("This command needs a valid model configuration (%s)", path);
    exit(NBFC_EXIT_FAILURE);
  }
}

int Service_Start(bool read_only) {
  pid_t pid = Service_GetPID();
  if (pid != -1) {
    Log_Info("Service already running (pid: %d, pidfile: %s)", pid, NBFC_PID_FILE);
    return NBFC_EXIT_SUCCESS;
  }

  const char* cmd = "nbfc_service -f";
  if (read_only)
    cmd = "nbfc_service -f -r";

  int ret = system(cmd);
  if (ret == -1) {
    Log_Error("Failed to start process: %s", strerror(errno));
    return NBFC_EXIT_FAILURE;
  }
  if (WEXITSTATUS(ret) == 127) {
    Log_Error("Can't run nbfc_service, make sure the binary is installed");
    return NBFC_EXIT_FAILURE;
  }

  // The NBFC service uses the same return statuses as the NBFC client,
  // so the result can be returned directly.
  return WEXITSTATUS(ret);
}

int Service_Stop(void) {
  pid_t pid = Service_GetPID();
  if (pid == -1) {
    Log_Error("Service not running");
    // Returning success if the service is not running is intentional.
    return NBFC_EXIT_SUCCESS;
  }

  Log_Info("Killing nbfc_service (%d)", pid);
  if (kill(pid, SIGINT) == -1) {
    Log_Error("Failed to kill nbfc_service process (%d): %s", pid, strerror(errno));
    return NBFC_EXIT_FAILURE;
  }

  unlink(NBFC_PID_FILE);
  return NBFC_EXIT_SUCCESS;
}

int Service_Restart(bool read_only) {
  Service_Stop();
  sleep_ms(1000);
  return Service_Start(read_only);
}
