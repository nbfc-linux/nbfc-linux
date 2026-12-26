#include <stdio.h>        // snprintf
#include <string.h>       // strcmp
#include <linux/limits.h> // PATH_MAX
#include <openssl/sha.h>

#include "../nbfc.h"
#include "../log.h"
#include "../macros.h"
#include "../memory.h"
#include "../file_utils.h"
#include "../nxjson_utils.h"

#include "check_root.h"
#include "client_global.h"
#include "curl_utils.h"

#define UPDATE_PARALLEL_DEFAULT 10

#define UPDATE_CONFIG_VERSION "1.0"

#define UPDATE_API_CONTENTS_URL \
  "https://api.github.com/repos/nbfc-linux/configs/contents/" UPDATE_CONFIG_VERSION "/configs"

#define UPDATE_API_MODEL_SUPPORT_URL \
  "https://raw.githubusercontent.com/nbfc-linux/configs/main/" UPDATE_CONFIG_VERSION "/model_support.json"

const struct cli99_Option Update_CommandLine[] = {
  cli99_Options_Include(&Main_CommandLine),
  {"-p|--parallel", Option_Update_Parallel, cli99_RequiredArgument},
  {"-q|--quiet",    Option_Update_Quiet,    cli99_NoArgument      },
  cli99_Options_End()
};

struct {
  int  parallel;
  bool quiet;
} Update_Options = {
  UPDATE_PARALLEL_DEFAULT,
  false
};

// Represents if a file is up to date or needs to be downloaded
enum FileState {
  FileState_UpToDate = 0,
  FileState_New,
  FileState_Changed
};
typedef enum FileState FileState;

// Data structure used for getting file listing using GitHub's API
struct GitHubFile {
  char* name;
  char* download_url;
  char  sha[SHA_DIGEST_LENGTH * 2 + 1];
  FileState state;
};
typedef struct GitHubFile GitHubFile;
declare_array_of(GitHubFile);

// Compute SHA1 sum of `data` with the size of `len` and store a string
// representation of the hash in `out`
static void compute_sha1(const char* data, size_t len, char* out) {
  unsigned char hash[SHA_DIGEST_LENGTH];

  SHA1((const unsigned char*) data, len, hash);

  for (int i = 0; i < SHA_DIGEST_LENGTH; ++i) {
    snprintf(out + i * 2, 3, "%02x", hash[i]);
  }
}

// Checks if `path` equals `sha1sum`.
// Note: This is actually the checksum of the contents of the file including
//       a header: `blob <SIZE>\0<CONTENT>`
static bool File_Equals_Git_SHA1_Sum(const char* path, const char* sha1sum) {
  char buf[NBFC_MAX_FILE_SIZE];
  char size_plus_content[NBFC_MAX_FILE_SIZE + 64];
  char hash[SHA_DIGEST_LENGTH * 2 + 1] = {0};

  FileResult res = File_Read(buf, sizeof(buf), path);
  if (! res.ok) {
    Log_Error("Error reading file: %s: %s", path, strerror(errno));
    return false;
  }

  int len = snprintf(size_plus_content, sizeof(size_plus_content), "blob %lu%c%s",
    res.len, 0, buf);

  compute_sha1(size_plus_content, (size_t) len, hash);

  return !strcmp(sha1sum, hash);
}

// Checks if each file in `files` is either a new file (not present in any
// configuration directory) or is different to existing files or does not
// need an update at all.
static void Files_Set_FileState(array_of(GitHubFile)* files) {
  char path[PATH_MAX];

  for_each_array(GitHubFile*, file, *files) {
    snprintf(path, sizeof(path), "%s/%s", NBFC_MODEL_CONFIGS_DIR_MUTABLE, file->name);
    if (File_Exists(path)) {
      if (File_Equals_Git_SHA1_Sum(path, file->sha)) {
        file->state = FileState_UpToDate;
        continue;
      }
      else {
        file->state = FileState_Changed;
        continue;
      }
    }

    snprintf(path, sizeof(path), "%s/%s", NBFC_MODEL_CONFIGS_DIR, file->name);
    if (File_Exists(path)) {
      if (File_Equals_Git_SHA1_Sum(path, file->sha)) {
        file->state = FileState_UpToDate;
        continue;
      }
      else {
        file->state = FileState_Changed;
        continue;
      }
    }

    file->state = FileState_New;
  }
}

// Print a short summary
static void Print_Summary(const array_of(GitHubFile)* files) {
  int files_new = 0;
  int files_changed = 0;

  for_each_array(GitHubFile*, file, *files) {
    if (file->state == FileState_New)
      ++files_new;
    else if (file->state == FileState_Changed)
      ++files_changed;
  }

  Log_Info("New files: %d   Files changed: %d", files_new, files_changed);
}

// Iterates through an array of GitHubFile and returns a CURL instance
// for the next file that needs to be downloaded or NULL if there
// are no remaining files.
static CURL* Get_Next_Download(array_of(GitHubFile)* files, array_size_t* iter) {
next_file:
  if (*iter >= files->size)
    return NULL;

  if (files->data[*iter].state == FileState_UpToDate) {
    ++*iter;
    goto next_file;
  }

  const char* url  = files->data[*iter].download_url;
  const char* file = files->data[*iter].name;
  char path[PATH_MAX];
  snprintf(path, sizeof(path), "%s/%s", NBFC_MODEL_CONFIGS_DIR_MUTABLE, file);
  ++*iter;
  return CurlWithMem_Create(url, path);
}

static int Curl_Parallel_Download_Files(array_of(GitHubFile)* files, int parallel) {
  int ret = 0;
  array_size_t files_iter = 0;
  CURLMcode mc;

  CURLM* multi = curl_multi_init();
  if (! multi) {
    Log_Error("curl_multi_init() failed");
    return -1;
  }

  for (int i = 0; i < parallel; ++i) {
    CURL* curl = Get_Next_Download(files, &files_iter);
    if (! curl)
      break;

    mc = curl_multi_add_handle(multi, curl);
    if (mc != CURLM_OK) {
      Log_Error("curl_multi_add_handle() failed");
      ret = -1;
      goto end;
    }
  }

  int still_running = 0;

  do {
    int numfds;

    mc = curl_multi_perform(multi, &still_running);
    if (mc != CURLM_OK) {
      Log_Error("curl_multi_perform() failed");
      ret = -1;
      goto end;
    }

    mc = curl_multi_wait(multi, NULL, 0, 1000, &numfds);
    if (mc != CURLM_OK) {
      Log_Error("curl_multi_wait() failed");
      ret = -1;
      goto end;
    }

    CURLMsg* msg;
    int msgs_left;

    while ((msg = curl_multi_info_read(multi, &msgs_left))) {
      if (msg->msg == CURLMSG_DONE) {
        CURL* easy = msg->easy_handle;
        CURLcode code = msg->data.result;
        CurlMemory* mem;
        curl_easy_getinfo(easy, CURLINFO_PRIVATE, &mem);

        if (code != CURLE_OK) {
          Log_Download_Failed(mem->url, code);
          ret = -1;
        }
        else {
          if (! Update_Options.quiet)
            Log_Download_Finished(mem->url);

          if (! CurlMemory_WriteFile(mem)) {
            Log_Write_Failed(mem->path, errno);
            ret = -1;
          }
        }

        curl_multi_remove_handle(multi, easy);
        CurlWithMem_Destroy(easy);

        easy = Get_Next_Download(files, &files_iter);
        if (easy) {
          mc = curl_multi_add_handle(multi, easy);
          if (mc != CURLM_OK) {
            Log_Error("curl_multi_add_handle() failed");
            ret = -1;
            goto end;
          }
          ++still_running;
        }
      }
    }
  } while (still_running);

end:
  curl_multi_cleanup(multi);
  return ret;
}

// Download `url`, parse the content as JSON and fill up the array specified
// in `out`.
//
// Return 0 on success and -1 on failure.
//
// Note: `out` has to be freed regardless of the return code.
static int GitHub_Get_Dir_Contents(const char* url, array_of(GitHubFile)* out) {
  int ret = 0;
  CURL* curl;
  CURLcode code;
  char* response = NULL;
  const nx_json* root = NULL;

  memset(out, 0, sizeof(*out));

  curl = CurlWithMem_Create(url, NULL);

  struct curl_slist* headers = NULL;
  struct curl_slist* temp;

  temp = curl_slist_append(headers, "Accept: application/vnd.github+json");
  if (! temp) {
    Log_Error("curl_slist_append() failed");
    ret = -1;
    goto end;
  }
  headers = temp;

  temp = curl_slist_append(headers, "X-GitHub-Api-Version: 2022-11-28");
  if (! temp) {
    Log_Error("curl_slist_append() failed");
    ret = -1;
    goto end;
  }
  headers = temp;

  code = curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  if (code != CURLE_OK) {
    Log_Error("curl_easy_setopt(%s) failed", Curl_Get_EasyOpt_Name(CURLOPT_HTTPHEADER));
    ret = -1;
    goto end;
  }

  code = curl_easy_perform(curl);
  if (code != CURLE_OK) {
    Log_Download_Failed(url, code);
    ret = -1;
    goto end;
  }

  long http_code;
  code = curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
  if (code != CURLE_OK) {
    Log_Error("curl_easy_getinfo() failed");
    ret = -1;
    goto end;
  }

  if (http_code != 200) {
    Log_Error("Download failed: %s (server returned HTTP %ld)", url, http_code);
    ret = -1;
    goto end;
  }

  if (! Update_Options.quiet)
    Log_Download_Finished(url);

  response = CurlWithMem_StealData(curl);
  root = nx_json_parse_utf8(response);

  if (! root) {
    Log_Error("Received data is not valid JSON: %s", NX_JSON_MSGS[NX_JSON_ERROR]);
    ret = -1;
    goto end;
  }

  if (root->type != NX_JSON_ARRAY) {
    Log_Error("Received data is not a JSON array");
    ret = -1;
    goto end;
  }

  array_calloc(GitHubFile, *out, root->val.children.length);

  nx_json_for_each(object, root) {
    if (object->type != NX_JSON_OBJECT) {
      Log_Error("Item is not a JSON object");
      continue;
    }

    const char* name = NULL;
    const char* sha = NULL;
    const char* download_url = NULL;

    nx_json_for_each(member, object) {
      if (member->type == NX_JSON_STRING) {
        if (!strcmp(member->key, "name"))
          name = member->val.text;
        else if (!strcmp(member->key, "sha"))
          sha = member->val.text;
        else if (!strcmp(member->key, "download_url"))
          download_url = member->val.text;
      }
    }

    if (name == NULL) {
      Log_Error("Field missing: \"name\"");
      continue;
    }

    if (download_url == NULL) {
      Log_Error("Field missing: \"download_url\"");
      continue;
    }

    if (sha == NULL) {
      Log_Warn("Field missing: \"sha\"");
      sha = "";
    }

    GitHubFile* file = &out->data[out->size++];
    file->name = Mem_Strdup(name);
    file->download_url = Mem_Strdup(download_url);
    snprintf(file->sha, sizeof(file->sha), "%s", sha);
  }

end:
  CurlWithMem_Destroy(curl);
  curl_slist_free_all(headers);
  nx_json_free(root);
  Mem_Free(response);
  return ret;
}

// Update compatibility database (model_config.json)
static int UpdateModelCompatibilityDatabase(void) {
  int ret = 0;
  long http_code;
  CURL* curl = CurlWithMem_Create(UPDATE_API_MODEL_SUPPORT_URL, NBFC_MODEL_SUPPORT_FILE_MUTABLE);
  CURLcode code = curl_easy_perform(curl);

  if (code != CURLE_OK) {
    Log_Download_Failed(UPDATE_API_MODEL_SUPPORT_URL, code);
    ret = -1;
    goto end;
  }

  code = curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
  if (code != CURLE_OK) {
    Log_Error("curl_easy_getinfo() failed");
    ret = -1;
    goto end;
  }

  if (http_code != 200) {
    Log_Error("Download failed: %s (server returned HTTP %ld)",
      UPDATE_API_MODEL_SUPPORT_URL, http_code);
    ret = -1;
    goto end;
  }

  if (! Update_Options.quiet)
    Log_Download_Finished(UPDATE_API_MODEL_SUPPORT_URL);

  if (! CurlWithMem_WriteFile(curl)) {
    Log_Write_Failed(NBFC_MODEL_SUPPORT_FILE_MUTABLE, errno);
    ret = -1;
    goto end;
  }

end:
  CurlWithMem_Destroy(curl);
  return ret;
}

// Update configuration files
static int UpdateConfigurationFiles(void) {
  int ret = 0;
  array_of(GitHubFile) files = {0};

  // Get a list of configuration files in the GitHub repository
  if (GitHub_Get_Dir_Contents(UPDATE_API_CONTENTS_URL, &files) == -1) {
    Log_Error("Failed to download configuration file list");
    ret = -1;
    goto end;
  }

  // Check which files shall be updated (setting GitHubFile->state)
  Files_Set_FileState(&files);

  // Print a summary
  Print_Summary(&files);

  // Download configuration files
  if (Curl_Parallel_Download_Files(&files, Update_Options.parallel) == -1) {
    Log_Error("Some configuration files could not be downloaded");
    ret = -1;
    goto end;
  }

end:
  for_each_array(GitHubFile*, file, files) {
    Mem_Free(file->name);
    Mem_Free(file->download_url);
  }
  Mem_Free(files.data);
  return ret;
}

int Update(void) {
  check_root();
  int ret = NBFC_EXIT_SUCCESS;

  CURLcode code = curl_global_init(CURL_GLOBAL_DEFAULT);
  if (code != CURLE_OK) {
    Log_Error("curl_global_init() failed");
    return NBFC_EXIT_FAILURE;
  }

  Log_Info("Updating model compatibility database ...");
  if (UpdateModelCompatibilityDatabase() == -1)
    ret = NBFC_EXIT_FAILURE;

  Log_Info("Updating configuration files ...");
  if (UpdateConfigurationFiles() == -1)
    ret = NBFC_EXIT_FAILURE;

#if STRICT_CLEANUP
  curl_global_cleanup();
#endif

  return ret;
}
