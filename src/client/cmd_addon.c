#include <linux/limits.h> // PATH_MAX
#include <regex.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "check_root.h"
#include "client_global.h"
#include "curl_utils.h"
#include "../error.h"
#include "../file_utils.h"
#include "../help/client.help.h"
#include "../log.h"
#include "../memory.h"
#include "../nbfc.h"
#include "../nxjson.h"
#include "../nxjson_utils.h"
#include "../regex_utils.h"

/*
 * nbfc addon API:
 *
 * nbfc addon list [--complete]
 * nbfc addon install NAME [--build-from-source] [-y]
 */

#define ADDONS_JSON_URL \
  "https://raw.githubusercontent.com/nbfc-linux/nbfc-linux/main/endpoints/addons.json"

enum Addon_Command {
  Addon_Command_None = 0,
  Addon_Command_List,
  Addon_Command_Install,
};

const struct cli99_Option Addon_CommandLine[] = {
  cli99_Options_Include(&Main_CommandLine),
  {"command",             Option_Addon_Command,         cli99_NormalPositional},
  {"name",                Option_Addon_Name,            cli99_NormalPositional},
  {"--build-from-source", Option_Addon_BuildFromSource, cli99_NoArgument},
  {"--complete",          Option_Addon_Complete,        cli99_NoArgument},
  {"-y|--yes",            Option_Addon_Yes,             cli99_NoArgument},
  cli99_Options_End()
};

struct {
  enum Addon_Command command;
  const char* name;
  bool build_from_source;
  bool yes;
  bool complete;
} Addon_Options = {
  Addon_Command_None,
  NULL,
  false,
  false,
  false
};

enum Addon_Command Addon_Command_FromString(const char* s) {
  if (!strcmp(s, "list"))    return Addon_Command_List;
  if (!strcmp(s, "install")) return Addon_Command_Install;
  return Addon_Command_None;
}

// Asks a yes/no question; -y/--yes skips it. Without a TTY and without -y we
// abort (NBFC_EXIT_FAILURE). Only "y"/"Y" confirms; anything else cancels with
// success (RC 0).
static bool Addon_Confirm(const char* fmt, ...) {
  if (Addon_Options.yes)
    return true;

  if (!isatty(STDIN_FILENO)) {
    Log_Error("No TTY; use --yes to answer questions automatically");
    exit(NBFC_EXIT_FAILURE);
  }

  va_list ap;
  va_start(ap, fmt);
  vprintf(fmt, ap);
  va_end(ap);
  printf(" [y/N] ");
  fflush(stdout);

  bool confirmed = false;
  int c;

  while ((c = getchar()) != '\n' && c != EOF)
    if (c == 'y' || c == 'Y')
      confirmed = true;

  return confirmed;
}

typedef char Addon_OsInfo[256];

// Extracts KEY=*** from the text of an os-release file.
static bool Addon_OsReleaseGet(const char* text, const char* key, Addon_OsInfo out) {
  char pattern[64];
  // ERE bracket expressions treat a backslash literally; embed LF/CR as real bytes.
  snprintf(pattern, sizeof(pattern), "^ *%s=['\"]?([^\x0a\x0d'\"]*)", key);

  regmatch_t matches[2];
  if (!RegEx_Match(pattern, REG_EXTENDED | REG_NEWLINE, text, matches, 2))
    return false;

  size_t vlen = (size_t) (matches[1].rm_eo - matches[1].rm_so);

  if (vlen >= sizeof(Addon_OsInfo)) {
    Log_Error("Value of %s in os-release does not fit into %zu bytes", key, sizeof(Addon_OsInfo));
    exit(NBFC_EXIT_FAILURE);
  }

  RegEx_SubStr_Fixed(&matches[1], text, out, sizeof(Addon_OsInfo));
  return true;
}

static void Addon_Read_OsRelease(Addon_OsInfo id, Addon_OsInfo version_id, Addon_OsInfo id_like) {
  char text[NBFC_MAX_FILE_SIZE];
  FileResult r = File_Read(text, sizeof(text), "/etc/os-release");

  if (!r.ok)
    r = File_Read(text, sizeof(text), "/usr/lib/os-release");

  if (!r.ok) {
    Log_Error("Failed to read os-release");
    exit(NBFC_EXIT_FAILURE);
  }

  Addon_OsReleaseGet(text, "ID", id);
  Addon_OsReleaseGet(text, "VERSION_ID", version_id);
  Addon_OsReleaseGet(text, "ID_LIKE", id_like);
}

// Fetches a URL into a newly allocated NUL-terminated string.
static char* Addon_Fetch(const char* url) {
  CURL* curl = CurlWithMem_Create(url, NULL);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L); // GitHub release URLs redirect
  CURLcode code = curl_easy_perform(curl);

  if (code != CURLE_OK) {
    Log_Download_Failed(url, code);
    CurlWithMem_Destroy(curl);
    exit(NBFC_EXIT_FAILURE);
  }

  char* data = CurlWithMem_StealData(curl);
  CurlWithMem_Destroy(curl);

  if (!data) {
    Log_Error("Failed to fetch %s", url);
    exit(NBFC_EXIT_FAILURE);
  }

  return data;
}

// 0 = downloaded, 1 = cancelled by the user, -1 = error.
static int Addon_Download(const char* url, const char* path) {
  char cwd[PATH_MAX];
  if (!getcwd(cwd, sizeof(cwd)))
    snprintf(cwd, sizeof(cwd), ".");

  if (!Addon_Confirm("Do you want to download %s to %s?", url, cwd))
    return 1;

  if (File_Exists(path)) {
    if (!Addon_Confirm("File %s already exists. Overwrite?", path))
      return 1;
  }

  CURL* curl = CurlWithMem_Create(url, path);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L); // GitHub release URLs redirect
  CURLcode code = curl_easy_perform(curl);

  if (code != CURLE_OK) {
    Log_Download_Failed(url, code);
    CurlWithMem_Destroy(curl);
    return -1;
  }

  if (!CurlWithMem_WriteFile(curl)) {
    Log_Error("Failed to write %s", path);
    CurlWithMem_Destroy(curl);
    return -1;
  }

  CurlWithMem_Destroy(curl);
  Log_Download_Finished(url);
  return 0;
}

// Returns 0 on success/cancellation, NBFC_EXIT_FAILURE on a failing command.
static int Addon_Run_Command(const char* question, const char* command) {
  if (!Addon_Confirm(question, command))
    return NBFC_EXIT_SUCCESS;

  int rc = system(command);

  if (rc == -1 || !WIFEXITED(rc) || WEXITSTATUS(rc) != 0) {
    Log_Error("Command failed: %s", command);
    return NBFC_EXIT_FAILURE;
  }

  return NBFC_EXIT_SUCCESS;
}

static const nx_json* Addon_FindAddon(const nx_json* addons, const char* name) {
  if (!addons || addons->type != NX_JSON_ARRAY)
    return NULL;

  nx_json_for_each(addon, addons) {
    const nx_json* addon_name = nx_json_get(addon, "Name");

    if (addon_name && addon_name->type == NX_JSON_STRING && !strcmp(addon_name->val.text, name))
      return addon;
  }

  return NULL;
}

static const nx_json* Addon_FindPackageByOs(const nx_json* addon, const char* id, const char* version_id) {
  const nx_json* packages = nx_json_get(addon, "Packages");
  if (!packages || packages->type != NX_JSON_ARRAY)
    return NULL;

  nx_json_for_each(pkg, packages) {
    const nx_json* pkg_id = nx_json_get(pkg, "ID");
    const nx_json* pkg_version = nx_json_get(pkg, "VERSION_ID");

    if (!pkg_id || pkg_id->type != NX_JSON_STRING)
      continue;
    if (strcmp(pkg_id->val.text, id))
      continue;
    if (pkg_version && pkg_version->type != NX_JSON_STRING)
      continue;
    if (pkg_version && version_id && strcmp(pkg_version->val.text, version_id))
      continue;

    return pkg;
  }

  return NULL;
}

static const nx_json* Addon_FindGenericByOs(const nx_json* addon, const char* id, const char* id_like) {
  const nx_json* generics = nx_json_get(addon, "Generic");
  if (!generics || generics->type != NX_JSON_ARRAY)
    return NULL;

  const nx_json* found = NULL;

  nx_json_for_each(gen, generics) {
    const nx_json* rx = nx_json_get(gen, "ID_LIKE_REGEX");
    if (!rx || rx->type != NX_JSON_STRING)
      continue;

    if (RegEx_Match(rx->val.text, REG_EXTENDED | REG_NOSUB, id, NULL, 0) ||
        RegEx_Match(rx->val.text, REG_EXTENDED | REG_NOSUB, id_like, NULL, 0)) {
      found = gen;
      break;
    }
  }

  return found;
}

// Returns NBFC_EXIT_SUCCESS on success/cancellation, NBFC_EXIT_FAILURE on error.
static int Addon_DownloadAndInstallPackage(const nx_json* pkg) {
  const nx_json* url_node = nx_json_get(pkg, "URL");
  const nx_json* cmd_node = nx_json_get(pkg, "Command");

  if (!url_node || url_node->type != NX_JSON_STRING) {
    Log_Error("Addon %s: package entry has no URL", Addon_Options.name);
    return NBFC_EXIT_FAILURE;
  }

  if (!cmd_node || cmd_node->type != NX_JSON_STRING) {
    Log_Error("Addon %s: package entry has no Command", Addon_Options.name);
    return NBFC_EXIT_FAILURE;
  }

  const char* pkg_url = url_node->val.text;
  const char* base = strrchr(pkg_url, '/');
  base = base ? base + 1 : pkg_url;

  int dl = Addon_Download(pkg_url, base);
  if (dl == 1)
    return NBFC_EXIT_SUCCESS; // cancelled
  if (dl == -1)
    return NBFC_EXIT_FAILURE;

  return Addon_Run_Command("Do you want to install the package by executing: %s?", cmd_node->val.text);
}

// Returns NBFC_EXIT_SUCCESS on success/cancellation, NBFC_EXIT_FAILURE on error.
static int Addon_DownloadAndInstallGenericScript(const nx_json* gen) {
  const nx_json* url_node = nx_json_get(gen, "URL");
  const nx_json* cmd_node = nx_json_get(gen, "Command");

  if (!url_node || url_node->type != NX_JSON_STRING) {
    Log_Error("Addon %s: generic entry has no URL", Addon_Options.name);
    return NBFC_EXIT_FAILURE;
  }

  if (!cmd_node || cmd_node->type != NX_JSON_STRING) {
    Log_Error("Addon %s: generic entry has no Command", Addon_Options.name);
    return NBFC_EXIT_FAILURE;
  }

  const char* gen_url = url_node->val.text;
  const char* base = strrchr(gen_url, '/');
  base = base ? base + 1 : gen_url;

  int dl = Addon_Download(gen_url, base);
  if (dl == 1)
    return NBFC_EXIT_SUCCESS; // cancelled
  if (dl == -1)
    return NBFC_EXIT_FAILURE;

  if (chmod(base, 0755) != 0) {
    Log_Error("Failed to make %s executable", base);
    return NBFC_EXIT_FAILURE;
  }

  return Addon_Run_Command("Do you want to build and install the package by executing: %s?", cmd_node->val.text);
}

static int Addon_List(void) {
  char* text = Addon_Fetch(ADDONS_JSON_URL);
  const nx_json* root = nx_json_parse_utf8(text);

  if (!root) {
    Log_Error("Failed to parse %s", ADDONS_JSON_URL);
    Mem_Free(text);
    return NBFC_EXIT_FAILURE;
  }

  const nx_json* addons = nx_json_get(root, "Addons");
  if (!addons || addons->type != NX_JSON_ARRAY) {
    Log_Error("\"Addons\" missing or not an array in %s", ADDONS_JSON_URL);
    nx_json_free(root);
    Mem_Free(text);
    return NBFC_EXIT_FAILURE;
  }

  nx_json_for_each(addon, addons) {
    const nx_json* name = nx_json_get(addon, "Name");
    const nx_json* version = nx_json_get(addon, "Version");
    const nx_json* description = nx_json_get(addon, "Description");

    if (Addon_Options.complete) {
      printf("%s\t%s\n",
             name && name->type == NX_JSON_STRING ? name->val.text : "",
             description && description->type == NX_JSON_STRING ? description->val.text : "");
    } else {
      printf("%s %s %s\n",
             name && name->type == NX_JSON_STRING ? name->val.text : "",
             version && version->type == NX_JSON_STRING ? version->val.text : "",
             description && description->type == NX_JSON_STRING ? description->val.text : "");
    }
  }

  nx_json_free(root);
  Mem_Free(text);
  return NBFC_EXIT_SUCCESS;
}

static int Addon_Install(void) {
  check_root();

  if (!Addon_Options.name) {
    Log_Error("No addon name given");
    return NBFC_EXIT_CMDLINE;
  }

  char* text = Addon_Fetch(ADDONS_JSON_URL);
  const nx_json* root = nx_json_parse_utf8(text);

  if (!root) {
    Log_Error("Failed to parse %s", ADDONS_JSON_URL);
    Mem_Free(text);
    return NBFC_EXIT_FAILURE;
  }

  const nx_json* addons = nx_json_get(root, "Addons");
  const nx_json* addon = Addon_FindAddon(addons, Addon_Options.name);

  if (!addon) {
    Log_Error("No such addon: %s", Addon_Options.name);
    nx_json_free(root);
    Mem_Free(text);
    return NBFC_EXIT_FAILURE;
  }

  Addon_OsInfo id = {0}, version_id = {0}, id_like = {0};
  Addon_Read_OsRelease(id, version_id, id_like);

  int ret = NBFC_EXIT_SUCCESS;
  const nx_json* pkg = Addon_FindPackageByOs(addon, id, version_id);

  if (pkg) {
    ret = Addon_DownloadAndInstallPackage(pkg);

    if (ret == NBFC_EXIT_SUCCESS) {
      const nx_json* comment = nx_json_get(addon, "PostInstallComment");

      if (comment && comment->type == NX_JSON_STRING && comment->val.text[0])
        printf("%s\n", comment->val.text);
    }

    goto out;
  }

  const nx_json* gen = Addon_FindGenericByOs(addon, id, id_like);

  if (!gen) {
    Log_Error("No packages for operating system %s found", id);
    ret = NBFC_EXIT_FAILURE;
    goto out;
  }

  if (!Addon_Options.build_from_source) {
    printf("A package for %s can be built and installed from source. Pass --build-from-source.\n", id);
    goto out;
  }

  ret = Addon_DownloadAndInstallGenericScript(gen);

  if (ret == NBFC_EXIT_SUCCESS) {
    const nx_json* comment = nx_json_get(addon, "PostInstallComment");

    if (comment && comment->type == NX_JSON_STRING && comment->val.text[0])
      printf("%s\n", comment->val.text);
  }

out:
  nx_json_free(root);
  Mem_Free(text);
  return ret;
}

int Addon(void) {
  switch (Addon_Options.command) {
  case Addon_Command_List:
    return Addon_List();
  case Addon_Command_Install:
    return Addon_Install();
  default:
    printf("%s", CLIENT_ADDON_HELP_TEXT);
    return NBFC_EXIT_CMDLINE;
  }
}
