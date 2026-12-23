#ifndef NBFC_CLIENT_GLOBAL_H_
#define NBFC_CLIENT_GLOBAL_H_

#include "../cli99.h"

enum Option {
  Option_None = 0,

  // General options
  Option_Help,
  Option_Version,

  // Command
  Option_Command,

  // Status options
  Option_Status_All,
  Option_Status_Service,
  Option_Status_Fan,
  Option_Status_Watch,
  Option_Status_Json,

  // Sensors options
  Option_Sensors_Command,
  Option_Sensors_Fan,
  Option_Sensors_Sensor,
  Option_Sensors_Algorithm,
  Option_Sensors_Force,

  // Config options
  Option_Config_List,
  Option_Config_Recommend,
  Option_Config_Set,
  Option_Config_Apply,
  Option_Config_Threshold,
  Option_Config_Yes,

  // Rate-Config options
  Option_RateConfig_File,
  Option_RateConfig_DsdtFile,
  Option_RateConfig_DsdtDir,
  Option_RateConfig_All,
  Option_RateConfig_FullHelp,
  Option_RateConfig_Json,
  Option_RateConfig_Input,
  Option_RateConfig_Rules,
  Option_RateConfig_NoDownload,
  Option_RateConfig_PrintRules,
  Option_RateConfig_MinScore,
  Option_RateConfig_Unverified,
  Option_RateConfig_Bad,
  Option_RateConfig_Quiet,
  Option_RateConfig_FanCount,

  // Test-Config options
  Option_TestConfig_Action,
  Option_TestConfig_Input,
  Option_TestConfig_Output,
  Option_TestConfig_Cpu,
  Option_TestConfig_Gpu,
  Option_TestConfig_Interval,
  Option_TestConfig_Break,
  Option_TestConfig_Threshold,

  // Acpi-Dump options
  Option_AcpiDump_Command,
  Option_AcpiDump_DsdtFile,
  Option_AcpiDump_DsdtDir,
  Option_AcpiDump_Json,
  Option_AcpiDump_Unverified,
  Option_AcpiDump_Prefix,

  // Set options
  Option_Set_Auto,
  Option_Set_Speed,
  Option_Set_Fan,

  // Start/Restart options
  Option_Start_ReadOnly,

  // Update options
  Option_Update_Parallel,
  Option_Update_Quiet,

  // Addon options
  Option_Addon_Command,
  Option_Addon_Name,
  Option_Addon_BuildFromSource,
  Option_Addon_Complete,
  Option_Addon_Yes,

  // Support options
  Option_Support_UploadFirmware,
  Option_Support_PrintCommand,
  Option_Support_CreateArchive,

  // Show-Variable options
  Option_ShowVariable_Variable,

  // Xml2Json options
  Option_Xml2Json_File,
};

extern const struct cli99_Option Main_CommandLine[];

#endif
