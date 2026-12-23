// The data structures returned by nxjson are temporary and are loaded into proper C structs.
// We allocate memory from a pool to avoid malloc() and reduce memory usage.
#define NX_JSON_CALLOC(SIZE) ((nx_json*) NXJSON_Memory_Calloc(1, SIZE))
#define NX_JSON_FREE(JSON)   (NXJSON_Memory_Free((void*) (JSON)))

#define _GNU_SOURCE

#include <float.h>    // FLT_MAX
#include <limits.h>   // INT_MAX
#include <locale.h>   // setlocale, LC_NUMERIC
#include <stdio.h>    // printf
#include <string.h>   // strcmp
#include <unistd.h>   // geteuid

#include "help/client.help.h"
#include "log.h"
#include "nbfc.h"
#include "parse_number.h"
#include "parse_double.h"
#include "client/client_global.h"

#include "acpi_call.c"
#include "buffer.c"
#include "log.c"
#include "lua_bindings.c"
#include "error.c"
#include "ec.c"
#include "ec_linux.c"
#include "ec_sys_linux.c"
#include "ec_dummy.c"
#include "ec_cache.c"
#include "fan.c"
#include "file_utils.c"
#include "model_config.c"
#include "fs_sensors.c"
#include "io_utils.c"
#include "nvidia.c"
#include "memory.c"
#include "nxjson_memory.c"
#include "process.c"
#include "program_name.c"
#include "protocol.c"
#include "nxjson.c"
#include "nxjson_write.c"
#include "service_config.c"
#include "trace.c"
#include "cli99.c"
#include "mkdir_p.c"
#include "regex_utils.c"
#include "acpi_analysis.c"
#include "aml_lexer.c"
#include "aml_parser.c"
#include "aml_analysis.c"
#include "config_analysis.c"
#include "config_rating.c"
#include "config_rating_rules.c"
#include "model_config_utils.c"
#include "model_config_to_json.c"
#include "register_write_configuration_utils.c"
#include "spearman.c"
#include "str_functions.c"
#include "stress.c"
#include "temperature_threshold_manager.c"
#include "vfio.c"
#include "xml2json.c"
#include "dmi.c"
#include "client/curl_utils.c"
#include "client/config_files.c"
#include "client/service_control.c"

const EC_VTable* ec = NULL;

const struct cli99_Option Main_CommandLine[] = {
  {"-h|--help",     Option_Help,       cli99_NoArgument      },
  {"-v|--version",  Option_Version,    cli99_NoArgument      },
  {"command",       Option_Command,    cli99_NormalPositional},
  cli99_Options_End()
};

// ============================================================================
// Commands
// ============================================================================

#include "client/cmd_start_stop.c"
#include "client/cmd_status.c"
#include "client/cmd_sensors.c"
#include "client/cmd_config.c"
#include "client/cmd_set.c"
#include "client/cmd_update.c"
#include "client/cmd_addon.c"
#include "client/cmd_show_variable.c"
#include "client/cmd_misc.c"
#include "client/cmd_warranty.c"
#include "client/cmd_support.c"
#include "client/cmd_acpi_dump.c"
#include "client/cmd_rate_config.c"
#include "client/cmd_reset_ec.c"
#include "client/cmd_suspend_resume.c"
#include "client/cmd_test_config.c"
#include "client/cmd_xml2json.c"

#define NBFC_CLIENT_COMMANDS \
  o("set",              Set,              SET,              Set)           \
  o("status",           Status,           STATUS,           Status)        \
  o("start",            Start,            START,            Start)         \
  o("stop",             Stop,             STOP,             Main)          \
  o("restart",          Restart,          RESTART,          Start)         \
  o("sensors",          Sensors,          SENSORS,          Sensors)       \
  o("config",           Config,           CONFIG,           Config)        \
  o("rate-config",      RateConfig,       RATE_CONFIG,      RateConfig)    \
  o("test-config",      TestConfig,       TEST_CONFIG,      TestConfig)    \
  o("acpi-dump",        AcpiDump,         ACPI_DUMP,        AcpiDump)      \
  o("update",           Update,           UPDATE,           Update)        \
  o("addon",            Addon,            ADDON,            Addon)         \
  o("wait-for-hwmon",   Wait_For_Hwmon,   WAIT_FOR_HWMON,   Main)          \
  o("get-model-name",   Get_Model_Name,   GET_MODEL,        Main)          \
  o("complete-fans",    Complete_Fans,    COMPLETE_FANS,    Main)          \
  o("complete-sensors", Complete_Sensors, COMPLETE_SENSORS, Main)          \
  o("show-variable",    ShowVariable,     SHOW_VARIABLE,    ShowVariable)  \
  o("xml2json",         Xml2Json,         XML2JSON,         Xml2Json)      \
  o("warranty",         Warranty,         WARRANTY,         Main)          \
  o("donate",           Donate,           SUPPORT,          Main)          \
  o("support",          Support,          SUPPORT,          Support)       \
  o("help",             Help,             HELP,             Main)          \
  o("faq",              FAQ,              FAQ,              Main)          \
  o("suspend",          Suspend,          SUSPEND,          Main)          \
  o("resume",           Resume,           RESUME,           Main)          \
  o("reset-ec",         ResetEc,          RESET_EC,         Main)
//  COMMAND             ENUM              HELP TEXT         COMMANDLINE

enum Command {
#define o(COMMAND, ENUM, HELP, OPTIONS)  Command_ ## ENUM,
  NBFC_CLIENT_COMMANDS
  Command_End
#undef o
};

static const char* HelpTexts[] = {
#define o(COMMAND, ENUM, HELP, OPTIONS)  CLIENT_ ## HELP ## _HELP_TEXT,
  NBFC_CLIENT_COMMANDS
#undef o
};

static const char* CommandNames[] = {
#define o(COMMAND, ENUM, HELP, OPTIONS)  COMMAND,
  NBFC_CLIENT_COMMANDS
#undef o
};

static enum Command Command_FromString(const char* s) {
  for (int i = 0; i < ARRAY_SSIZE(CommandNames); ++i)
    if (!strcmp(CommandNames[i], s))
      return (enum Command) i;

  return Command_End;
}

static const struct cli99_Option* Options[] = {
#define o(COMMAND, ENUM, HELP, OPTIONS)  OPTIONS ## _CommandLine,
  NBFC_CLIENT_COMMANDS
#undef o
};

// ============================================================================
// Main
// ============================================================================

int main(int argc, char* const argv[]) {
  Program_Name_Set(argv[0]);
  setlocale(LC_NUMERIC, "C"); // for json floats

  if (geteuid() == 0) {
    if (mkdir_p(NBFC_CONFIG_DIR, 0755) < 0) {
      Log_Error("Cannot create directory: %s: %s", NBFC_CONFIG_DIR, strerror(errno));
      exit(NBFC_EXIT_FAILURE);
    }

    if (mkdir_p(NBFC_MODEL_CONFIGS_DIR_MUTABLE, 0755) < 0) {
      Log_Error("Cannot create directory: %s: %s", NBFC_MODEL_CONFIGS_DIR_MUTABLE, strerror(errno));
      exit(NBFC_EXIT_FAILURE);
    }
  }

  if (argc == 1) {
    printf(CLIENT_HELP_HELP_TEXT);
    return NBFC_EXIT_CMDLINE;
  }

  int64_t o;
  const char* err;
  enum Command cmd = Command_Help;
  struct cli99 p;
  cli99_Init(&p, Main_CommandLine, argv, argc);
  while ((o = cli99_GetOpt(&p))) {
    switch (o) {

    // ========================================================================
    // General options
    // ========================================================================

    case Option_Help:
      printf("%s", HelpTexts[cmd]);
      return NBFC_EXIT_SUCCESS;

    case Option_Version:
      printf("nbfc " NBFC_VERSION "\n");
      return NBFC_EXIT_SUCCESS;

    // ========================================================================
    // Command
    // ========================================================================

    case Option_Command:
      cmd = Command_FromString(p.optarg);
      if (cmd == Command_End) {
        Log_Error("Invalid command: %s", p.optarg);
        return NBFC_EXIT_CMDLINE;
      }

      if (cmd == Command_Help) {
        printf("%s", HelpTexts[Command_Help]);
        return NBFC_EXIT_SUCCESS;
      }

      p.options = Options[cmd];
      break;

    // ========================================================================
    // Status options
    // ========================================================================

    case Option_Status_All:
      Status_Options.all = true;
      break;

    case Option_Status_Service:
      Status_Options.service = true;
      break;

    case Option_Status_Fan:
      {
        const array_size_t fan = (array_size_t) parse_number(p.optarg, 0, INT_MAX, &err);
        if (err) {
          Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
          return NBFC_EXIT_CMDLINE;
        }

        array_of(array_size_t)* fans = &Status_Options.fans;
        bool have_fan = false;

        for_each_array(array_size_t*, fan1, *fans) {
          if (*fan1 == fan) {
            have_fan = true;
            break;
          }
        }

        if (! have_fan) {
          fans->size++;
          array_realloc(array_size_t, *fans, fans->size);
          fans->data[fans->size - 1] = fan;
        }
      }
      break;

    case Option_Status_Watch:
      Status_Options.watch = (float) parse_double(p.optarg, 0.1, FLT_MAX, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_Status_Json:
      Status_Options.json = true;
      break;

    // ========================================================================
    // Sensors options
    // ========================================================================

    case Option_Sensors_Command:
      Sensors_Options.command = Sensors_Command_FromString(p.optarg);
      if (Sensors_Options.command == Sensors_Command_None) {
        Log_Error("%s: Invalid command: %s", "sensors", p.optarg);
        return NBFC_EXIT_CMDLINE;
      }

      if (Sensors_Options.command == Sensors_Command_Set)
        p.options = Sensors_Set_CommandLine;

      break;

    case Option_Sensors_Fan:
      Sensors_Options.fan = (array_size_t) parse_number(p.optarg, 0, INT_MAX, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_Sensors_Sensor:
      {
        array_of(str)* sensors = &Sensors_Options.sensors;
        sensors->size++;
        array_realloc(str, *sensors, sensors->size);
        sensors->data[sensors->size - 1] = p.optarg;
      }
      break;

    case Option_Sensors_Algorithm:
      Sensors_Options.algorithm = TemperatureAlgorithmType_FromString(p.optarg);
      if (Sensors_Options.algorithm == TemperatureAlgorithmType_Unset) {
        Log_Error("%s: %s: %s", p.option->optstring, "Invalid value", p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_Sensors_Force:
      Sensors_Options.force = true;
      break;

    // ========================================================================
    // Config options
    // ========================================================================

    case Option_Config_Apply:
      Set_Config_Action(Config_Action_Apply);
      Config_Options.config = p.optarg;
      break;

    case Option_Config_Set:
      Set_Config_Action(Config_Action_Set);
      Config_Options.config = p.optarg;
      break;

    case Option_Config_List:
      Set_Config_Action(Config_Action_List);
      break;

    case Option_Config_Recommend:
      Set_Config_Action(Config_Action_Recommend);
      break;

    case Option_Config_Threshold:
      Config_Options.threshold = (float) parse_double(p.optarg, 0.0, 100.0, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_Config_Yes:
      Config_Options.yes = true;
      break;

    // ========================================================================
    // Set options
    // ========================================================================

    case Option_Set_Auto:
      if (Set_Options.speed != -2.0f) {
        Log_Error("Options -a|--auto or -s|--speed may only be specified once");
        return NBFC_EXIT_CMDLINE;
      }

      Set_Options.speed = -1.0f;
      break;

    case Option_Set_Speed:
      if (Set_Options.speed != -2.0f) {
        Log_Error("Options -a|--auto or -s|--speed may only be specified once");
        return NBFC_EXIT_CMDLINE;
      }

      Set_Options.speed = (float) parse_double(p.optarg, 0, 100, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_Set_Fan:
      if (Set_Options.fan != -1) {
        Log_Error("Option %s may only be specified once", p.option->optstring);
        return NBFC_EXIT_CMDLINE;
      }

      Set_Options.fan = (int) parse_number(p.optarg, 0, INT_MAX, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    // ========================================================================
    // Update options
    // ========================================================================

    case Option_Update_Parallel:
      Update_Options.parallel = (int) parse_number(p.optarg, 1, INT_MAX, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_Update_Quiet:
      Update_Options.quiet = true;
      break;

    // ========================================================================
    // Addon options
    // ========================================================================

    case Option_Addon_Command:
      Addon_Options.command = Addon_Command_FromString(p.optarg);
      break;

    case Option_Addon_Name:
      Addon_Options.name = p.optarg;
      break;

    case Option_Addon_BuildFromSource:
      Addon_Options.build_from_source = true;
      break;

    case Option_Addon_Complete:
      Addon_Options.complete = true;
      break;

    case Option_Addon_Yes:
      Addon_Options.yes = true;
      break;

    // ========================================================================
    // Start/Restart options
    // ========================================================================

    case Option_Start_ReadOnly:
      Start_Options.read_only = true;
      break;

    // ========================================================================
    // Support options
    // ========================================================================

    case Option_Support_UploadFirmware:
      Support_Options.action = Support_Action_UploadFirmware;
      break;

    case Option_Support_PrintCommand:
      Support_Options.action = Support_Action_PrintCommand;
      break;

    case Option_Support_CreateArchive:
      Support_Options.action = Support_Action_CreateArchive;
      Support_Options.archive_file = p.optarg;
      break;

    // ========================================================================
    // Rate-Config options
    // ========================================================================

    case Option_RateConfig_All:
      RateConfig_SetAction(RateConfig_Action_RateAll, p.option->optstring);
      break;

    case Option_RateConfig_File:
      RateConfig_SetAction(RateConfig_Action_RateFile, p.option->optstring);
      RateConfig_Options.file = p.optarg;
      break;

    case Option_RateConfig_Input:
      RateConfig_SetAction(RateConfig_Action_RateFromFile, p.option->optstring);
      RateConfig_Options.input_file = p.optarg;
      break;

    case Option_RateConfig_FullHelp:
      RateConfig_SetAction(RateConfig_Action_PrintFullHelp, p.option->optstring);
      break;

    case Option_RateConfig_PrintRules:
      RateConfig_SetAction(RateConfig_Action_PrintRules, p.option->optstring);
      break;

    case Option_RateConfig_DsdtFile:
      array_realloc(str, RateConfig_Options.dsdt_files, (RateConfig_Options.dsdt_files.size + 1));
      RateConfig_Options.dsdt_files.data[RateConfig_Options.dsdt_files.size] = Mem_Strdup(p.optarg);
      RateConfig_Options.dsdt_files.size++;
      break;

   case Option_RateConfig_DsdtDir:
      RateConfig_Options.dsdt_dir = p.optarg;
      break;

   case Option_RateConfig_Rules:
      RateConfig_Options.rules_file = p.optarg;
      break;

   case Option_RateConfig_NoDownload:
      RateConfig_Options.no_download = true;
      break;

    case Option_RateConfig_Json:
      RateConfig_Options.json = true;
      break;

    case Option_RateConfig_Unverified:
      RateConfig_Options.unverified = true;
      break;

    case Option_RateConfig_MinScore:
      RateConfig_Options.min_score_set = true;
      RateConfig_Options.min_score = (float) parse_double(p.optarg, 0, 10, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_RateConfig_Bad:
      RateConfig_Options.filter = RateConfig_FilterBadOnly;
      break;

    case Option_RateConfig_Quiet:
      if (RateConfig_Options.style)
        RateConfig_Options.style--;
      break;

    case Option_RateConfig_FanCount:
      RateConfig_Options.fan_count = (uint8_t) parse_number(p.optarg, 0, 255, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    // ========================================================================
    // Test-Config options
    // ========================================================================

    case Option_TestConfig_Action:
      TestConfig_Options.action = TestConfig_Action_FromString(p.optarg);
      if (TestConfig_Options.action == TestConfig_Action_None) {
        Log_Error("%s: Invalid command: %s", "test-config", p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_TestConfig_Input:
      TestConfig_Options.input = p.optarg;
      break;

    case Option_TestConfig_Output:
      TestConfig_Options.output = p.optarg;
      break;

    case Option_TestConfig_Cpu:
      TestConfig_Options.cpu_workers = (size_t) parse_number(p.optarg, 1, 255, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_TestConfig_Gpu:
      TestConfig_Options.gpu_workers = (size_t) parse_number(p.optarg, 1, 255, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_TestConfig_Interval:
      TestConfig_Options.interval = (float) parse_double(
          p.optarg, TEST_CONFIG_MIN_INTERVAL, TEST_CONFIG_MAX_INTERVAL, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_TestConfig_Threshold:
      TestConfig_Options.threshold = (float) parse_double(
          p.optarg, TEST_CONFIG_MIN_THRESHOLD, TEST_CONFIG_MAX_THRESHOLD, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    case Option_TestConfig_Break:
      TestConfig_Options.break_ = (float) parse_double(
          p.optarg, TEST_CONFIG_MIN_BREAK, TEST_CONFIG_MAX_BREAK, &err);
      if (err) {
        Log_Error("%s: %s: %s", p.option->optstring, err, p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    // ========================================================================
    // Acpi-Dump options
    // ========================================================================

    case Option_AcpiDump_DsdtFile:
      array_realloc(str, AcpiDump_Options.files, (AcpiDump_Options.files.size + 1));
      AcpiDump_Options.files.data[AcpiDump_Options.files.size] = Mem_Strdup(p.optarg);
      AcpiDump_Options.files.size++;
      break;

    case Option_AcpiDump_DsdtDir:
      AcpiDump_Options.dir = p.optarg;
      break;

    case Option_AcpiDump_Json:
      AcpiDump_Options.json = true;
      break;

    case Option_AcpiDump_Unverified:
      AcpiDump_Options.unverified = true;
      break;

    case Option_AcpiDump_Prefix:
      if (p.optarg[0] == '\0') {
        Log_Error("%s: Empty prefix", p.option->optstring);
        return NBFC_EXIT_CMDLINE;
      }
      AcpiDump_Options.prefix = p.optarg;
      break;

    case Option_AcpiDump_Command:
      AcpiDump_Options.action = AcpiDump_CommandFromString(p.optarg, &p.options);
      if (AcpiDump_Options.action == AcpiDump_Action_None) {
        Log_Error("%s: Invalid command: %s", "acpi-dump", p.optarg);
        return NBFC_EXIT_CMDLINE;
      }
      break;

    // ========================================================================
    // Show-Variable options
    // ========================================================================

    case Option_ShowVariable_Variable:
      ShowVariable_Options.variable = p.optarg;
      break;

    // ========================================================================
    // Xml2Json options
    // ========================================================================

    case Option_Xml2Json_File:
      Xml2Json_Options.file = p.optarg;
      break;

    // ========================================================================
    // Error
    // ========================================================================

    default:
      Log_Error("%s: %s", cli99_StrError(p.error), p.error_cause);
      return NBFC_EXIT_CMDLINE;
    }
  }

  switch (cmd) {
  case Command_Start:             return Start();
  case Command_Stop:              return Stop();
  case Command_Restart:           return Restart();
  case Command_Config:            return Config();
  case Command_RateConfig:        return RateConfig();
  case Command_TestConfig:        return TestConfig();
  case Command_AcpiDump:          return AcpiDump();
  case Command_Set:               return Set();
  case Command_Status:            return Status();
  case Command_Sensors:           return Sensors();
  case Command_Update:            return Update();
  case Command_Addon:             return Addon();
  case Command_Wait_For_Hwmon:    return WaitForHwmon();
  case Command_Get_Model_Name:    return GetModelName();
  case Command_ShowVariable:      return ShowVariable();
  case Command_Complete_Fans:     return CompleteFans();
  case Command_Complete_Sensors:  return CompleteSensors();
  case Command_Warranty:          return Warranty();
  case Command_Donate:            return Support();
  case Command_Support:           return Support();
  case Command_Xml2Json:          return Xml2Json();
  case Command_FAQ:               return FAQ();
  case Command_Suspend:           return Suspend();
  case Command_Resume:            return Resume();
  case Command_ResetEc:           return ResetEc();
  default:                        return NBFC_EXIT_FAILURE;
  }
}
