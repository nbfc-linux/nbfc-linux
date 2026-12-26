#define CLIENT_HELP_HELP_TEXT                                                  \
 "Usage: nbfc [-h] [--version] COMMAND [...]\n"                                \
 "\n"                                                                          \
 "NoteBook FanControl CLI Client\n"                                            \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 "  --version             Show program's version number and exit\n"            \
 "\n"                                                                          \
 "Service control commands:\n"                                                 \
 "    start               Start the service\n"                                 \
 "    stop                Stop the service\n"                                  \
 "    restart             Restart the service\n"                               \
 "    status              Show the service status\n"                           \
 "    config              List or apply configs\n"                             \
 "    set                 Control fan speed\n"                                 \
 "    sensors             Show or configure temperature sensors\n"             \
 "\n"                                                                          \
 "Miscellaneous commands:\n"                                                   \
 "    addon               List or install addons\n"                            \
 "    update              Download new configuration files\n"                  \
 "    wait-for-hwmon      Wait for /sys/class/hwmon/hwmon* files\n"            \
 "    get-model-name      Print out model name\n"                              \
 "    acpi-dump           Dumps information of your ACPI tables\n"             \
 "    rate-config         Rate a configuration file\n"                         \
 "    test-config         Test configuration files automatically\n"            \
 "    xml2json            Convert an XML configuration to JSON\n"              \
 "    help                Show help\n"                                         \
 "    support             Show how to support the project\n"                   \
 "    warranty            Show warranty\n"                                     \
 "    faq                 Show frequently asked questions\n"                   \
 "\n"                                                                          \
 "NBFC-Linux needs your support! Run `nbfc support` for details.\n"            \
 ""

#define CLIENT_START_HELP_TEXT                                                 \
 "Usage: nbfc start [-h] [-r]\n"                                               \
 "\n"                                                                          \
 "Start the NBFC service.\n"                                                   \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -r, --read-only       Start in read-only mode\n"                           \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_RESTART_HELP_TEXT                                               \
 "Usage: nbfc restart [-h] [-r]\n"                                             \
 "\n"                                                                          \
 "Restart the NBFC service.\n"                                                 \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -r, --read-only       Restart in read-only mode\n"                         \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_CONFIG_HELP_TEXT                                                \
 "Usage: nbfc config [-h] (-l | -r | -s CONFIG)\n"                             \
 "\n"                                                                          \
 "Set or list configurations for the NBFC service.\n"                          \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 "  -l, --list            List all available configs\n"                        \
 "  -s, --set CONFIG      Set a configuration\n"                               \
 "  -r, --recommend       List configs with a similar notebook model name\n"   \
 "  -t, --threshold PERCENT\n"                                                 \
 "                        With -r|--recommend: Set similarity threshold\n"     \
 "\n"                                                                          \
 "If CONFIG is \"auto\", the service will attempt to automatically select\n"   \
 "a matching configuration.\n"                                                 \
 "\n"                                                                          \
 "CONFIG is the configuration filename without the \".json\" extension,\n"     \
 "not the value of the \"NotebookModel\" field inside the configuration file.\n"\
 ""

#define CLIENT_RATE_CONFIG_HELP_TEXT                                           \
 "Usage: nbfc rate-config [-h|-H] [-d|--dsdt=FILE] [-j] (-a | <FILE>)\n"       \
 "\n"                                                                          \
 "Rates a configuration by analyzing whether it appears safe to execute\n"     \
 "on the current system.\n"                                                    \
 "\n"                                                                          \
 "By default, the DSDT and all SSDTs are read from /sys/firmware/acpi/tables.\n"\
 "\n"                                                                          \
 "Please run `nbfc rate-config --full-help` for a full explanation of how\n"   \
 "to interpret these results.\n"                                               \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 "  -H, --full-help       Show full help\n"                                    \
 "  -a, --all             Rate all available configuration files\n"            \
 "  -b, --bad             List only bad configs that are otherwise omitted\n"  \
 "  -d, --dsdt FILE       Use an alternative DSDT file\n"                      \
 "  -D, --dsdt-dir DIR    Use an alternative DSDT directory\n"                 \
 "  -f, --fan-count NUM   Limit configurations by fan count\n"                 \
 "  -i, --input FILE      Read configuration files from FILE\n"                \
 "  -j, --json            Use JSON output\n"                                   \
 "  -m, --min-score SCORE Set minimum rating threshold for configurations\n"   \
 "  -n, --no-download     Don't download rules from the repository\n"          \
 "  -r, --rules FILE      Use an alternative rules file\n"                     \
 "  -u, --unverified      Include unverified EC registers (USE WITH CAUTION)\n"\
 "  -q, --quiet           Do not print register ratings\n"                     \
 "  --print-rules         Print configuration rating rules\n"                  \
 ""

#define CLIENT_TEST_CONFIG_HELP_TEXT                                           \
 "Usage: nbfc test-config (run | evaluate) [OPTIONS]\n"                        \
 "\n"                                                                          \
 "Test configurations automatically.\n"                                        \
 "\n"                                                                          \
 "This command should only be used in conjunction with `nbfc rate-config`.\n"  \
 "\n"                                                                          \
 "For example:\n"                                                              \
 "\n"                                                                          \
 "    sudo nbfc rate-config -aqq | sudo nbfc test-config run\n"                \
 "\n"                                                                          \
 "It should NOT be used to test arbitrary configurations.\n"                   \
 "\n"                                                                          \
 "Commands:\n"                                                                 \
 "  run [-i|--input INPUT] [-o|--output OUTPUT] [OPTIONS]\n"                   \
 "    Reads a list of configuration files from INPUT (default: STDIN)\n"       \
 "    Configurations will be loaded in read-only mode.\n"                      \
 "    The notebook's fans will be spun up by stressing the CPU/GPU while\n"    \
 "    reading back the fan speed for each configuration.\n"                    \
 "    A report will be written to OUTPUT (default: nbfc.test-config.result.json)\n"\
 "\n"                                                                          \
 "      -c, --cpu NUMBER\n"                                                    \
 "                        Set number of CPU workers\n"                         \
 "      -g, --gpu NUMBER\n"                                                    \
 "                        Set number of GPU workers (default: no workers)\n"   \
 "      -I, --interval SECONDS\n"                                              \
 "                        Set sample interval (default: 0.5)\n"                \
 "      -t, --threshold DELTA\n"                                               \
 "                        Stop when temperature difference falls below DELTA\n"\
 "                        (default: 2.0)\n"                                    \
 "      -b, --break SECONDS\n"                                                 \
 "                        Stop after the temperature difference has remained\n"\
 "                        below DELTA for SECONDS consecutive seconds\n"       \
 "                        (default: 10.0)\n"                                   \
 "\n"                                                                          \
 "  evaluate [-i|--input INPUT]\n"                                             \
 "    Evaluates a previously generated report file (default: nbfc.test-config.result.json)\n"\
 ""                                                                            \

#define CLIENT_ACPI_DUMP_HELP_TEXT                                             \
 "Usage: nbfc acpi-dump [-h] [-d|--dsdt=FILE] [-D|--dsdt-dir=DIR] <COMMAND>\n" \
 "\n"                                                                          \
 "Dumps information of your ACPI tables.\n"                                    \
 "\n"                                                                          \
 "By default, the DSDT and all SSDTs are read from /sys/firmware/acpi/tables.\n"\
 "\n"                                                                          \
 "Commands:\n"                                                                 \
 "  registers [-j|--json]\n"                                                   \
 "    List all available registers\n"                                          \
 "\n"                                                                          \
 "  ec-registers [-u|--unverified] [-j|--json]\n"                              \
 "    List all available EC registers\n"                                       \
 "\n"                                                                          \
 "  methods [-j|--json]\n"                                                     \
 "    List all available ACPI methods\n"                                       \
 "\n"                                                                          \
 "  dsl\n"                                                                     \
 "    Disassemble your ACPI tables\n"                                          \
 "\n"                                                                          \
 "  map [-u|--unverified]\n"                                                   \
 "    Print a map for `ec_probe -m|--map`\n"                                   \
 "\n"                                                                          \
 "  env [-u|--unverified] [-p|--prefix PREFIX]\n"                              \
 "    Print sourceable environment variables for EC registers\n"               \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 "  -d, --dsdt FILE       Use an alternative DSDT file\n"                      \
 "  -D, --dsdt-dir DIR    Use an alternative DSDT directory\n"                 \
 "  -j, --json            Use JSON output\n"                                   \
 "  -u, --unverified      Include unverified EC registers (USE WITH CAUTION)\n"\
 "  -p, --prefix PREFIX   Use an alternative prefix (default: \"EC_\")\n"      \
 ""

#define CLIENT_STATUS_HELP_TEXT                                                \
 "Usage: nbfc status [-h] (-a | -s | -f FAN INDEX) [-w SECONDS]\n"             \
 "\n"                                                                          \
 "Show status about the NBFC service.\n"                                       \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 "  -a, --all             Show service and fan status (default)\n"             \
 "  -s, --service         Show service status\n"                               \
 "  -f FAN INDEX, --fan FAN INDEX (zero based)\n"                              \
 "                        Show fan status\n"                                   \
 "  -w SECONDS, --watch SECONDS\n"                                             \
 "                        Show status periodically\n"                          \
 ""

#define CLIENT_SENSORS_HELP_TEXT                                               \
 "Usage: nbfc sensors (list | set | show) [OPTIONS...]\n"                      \
 "\n"                                                                          \
 "Configure fan sensors.\n"                                                    \
 "\n"                                                                          \
 "  list\n"                                                                    \
 "    List all available sensors and their temperature files.\n"               \
 "\n"                                                                          \
 "  show\n"                                                                    \
 "    Show all available fans and their sensor configuration.\n"               \
 "\n"                                                                          \
 "  set -f FAN INDEX [-s SENSOR...] [-a ALGORITHM]\n"                          \
 "    Configure sensors and algorithm for a fan.\n"                            \
 "\n"                                                                          \
 "      -f FAN INDEX, --fan FAN INDEX\n"                                       \
 "                        Fan to configure\n"                                  \
 "      -s SENSOR, --sensor SENSOR\n"                                          \
 "                        Sensor to add. Can be specified multiple times\n"    \
 "      -a ALGORITHM, --algorithm ALGORITHM\n"                                 \
 "                        Algorithm (Average, Min, Max)\n"                     \
 "      --force\n"                                                             \
 "                        Force applying sensors if not found\n"               \
 "\n"                                                                          \
 "    If no sensors are specified, the sensors in the fan config will be\n"    \
 "    cleared and defaults will be used.\n"                                    \
 "\n"                                                                          \
 "    If no algorithm is specified, the algorithm in the fan config will be\n" \
 "    cleared and the default will be used.\n"                                 \
 ""

#define CLIENT_SET_HELP_TEXT                                                   \
 "Usage: nbfc set [-h] (-a | -s PERCENT) [-f FAN INDEX]\n"                     \
 "\n"                                                                          \
 "Set the speed of fans.\n"                                                    \
 "\n"                                                                          \
 "If -f|--fan is not given, apply speed to all available fans.\n"              \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 "  -a, --auto            Set fan speed to profile-based control\n"            \
 "  -s PERCENT, --speed PERCENT\n"                                             \
 "                        Set fan speed to PERCENT\n"                          \
 "  -f FAN INDEX, --fan FAN INDEX\n"                                           \
 "                        Fan index (zero based)\n"                            \
 ""

#define CLIENT_STOP_HELP_TEXT                                                  \
 "Usage: nbfc stop [-h]\n"                                                     \
 "\n"                                                                          \
 "Stop the NBFC service.\n"                                                    \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_UPDATE_HELP_TEXT                                                \
 "Usage: nbfc update [-h] [-p NUM] [-q]\n"                                     \
 "\n"                                                                          \
 "Update the available configuration files and the model support database.\n"  \
 "\n"                                                                          \
 "Downloaded files will be stored in /var/lib/nbfc/configs.\n"                 \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 "  -p, --parallel NUM    Set the number of parallel downloads\n"              \
 "  -q, --quiet           Quiet mode\n"                                        \
 ""

#define CLIENT_WAIT_FOR_HWMON_HELP_TEXT                                        \
 "Usage: nbfc wait-for-hwmon [-h]\n"                                           \
 "\n"                                                                          \
 "Wait until files in /sys/class/hwmon are populated.\n"                       \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_GET_MODEL_HELP_TEXT                                             \
 "Usage: nbfc get-model-name [-h]\n"                                           \
 "\n"                                                                          \
 "Print out model name.\n"                                                     \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_SHOW_VARIABLE_HELP_TEXT                                         \
 "Usage: nbfc show-variable [-h] VARIABLE\n"                                   \
 "\n"                                                                          \
 "Print out a compile time variable.\n"                                        \
 "\n"                                                                          \
 "Available variables:\n"                                                      \
 "  - config_file\n"                                                           \
 "  - socket_file\n"                                                           \
 "  - pid_file\n"                                                              \
 "  - model_configs_dir\n"                                                     \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_COMPLETE_FANS_HELP_TEXT                                         \
 "Usage: nbfc complete-fans [-h]\n"                                            \
 "\n"                                                                          \
 "Used for completing shell command lines.\n"                                  \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_COMPLETE_SENSORS_HELP_TEXT                                      \
 "Usage: nbfc complete-sensors [-h]\n"                                         \
 "\n"                                                                          \
 "Used for completing shell command lines.\n"                                  \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_WARRANTY_HELP_TEXT                                              \
 "Usage: nbfc warranty [-h]\n"                                                 \
 "\n"                                                                          \
 "Print legal disclaimer and warranty info.\n"                                 \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define SUPPORT_PAYPAL_URL "https://paypal.me/BenjaminAbendroth"

#define SUPPORT_GITHUB_URL "https://github.com/nbfc-linux/nbfc-linux"

#define CLIENT_SUPPORT_HELP_TEXT                                               \
 "Usage: nbfc support [-h] [--upload-firmware] [--print-command]\n"            \
 "                         [--create-archive=FILE]\n"                          \
 "\n"                                                                          \
 "Displays information on how to support the project.\n"                       \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  --upload-firmware      Upload your notebook firmware without prompting\n"  \
 "  --print-command        Print command for manual firmware upload\n"         \
 "  --create-archive FILE  Create a tar.gz archive containing your firmware\n" \
 "  -h, --help             Show this help message and exit\n"                  \
 "\n"                                                                          \
 "Thank you for using NBFC-Linux!\n"                                           \
 "\n"                                                                          \
 "If you'd like to support the project, you can:\n"                            \
 "\n"                                                                          \
 " - Send a donation via PayPal:\n"                                            \
 "     " SUPPORT_PAYPAL_URL "\n"                                               \
 "\n"                                                                          \
 " - Simply star the project on GitHub:\n"                                     \
 "     " SUPPORT_GITHUB_URL "\n"                                               \
 "\n"                                                                          \
 " - Upload your notebook firmware:\n"                                         \
 "     $ sudo nbfc support --upload-firmware\n"                                \
 "\n"                                                                          \
 "Uploading your notebook firmware helps the developer to understand existing\n"\
 "configuration files.\n"                                                      \
 "\n"                                                                          \
 "Please create an issue on https://github.com/nbfc-linux/nbfc-linux if you\n" \
 "need help creating a configuration file for your notebook.\n"                \
 "\n"                                                                          \
 "The following data will be transmitted:\n"                                   \
 " - The laptop manufacturer (/sys/devices/virtual/dmi/id/sys_vendor)\n"       \
 " - The laptop model (/sys/devices/virtual/dmi/id/product_name)\n"            \
 " - The ACPI DSDT firmware table (/sys/firmware/acpi/tables/DSDT)\n"          \
 " - The ACPI SSDT firmware tables (/sys/firmware/acpi/tables/SSDT*)\n"        \
 "\n"                                                                          \
 "The preferred method for uploading your notebook firmware is to use:\n"      \
 "  $ sudo nbfc support --upload-firmware\n"                                   \
 "\n"                                                                          \
 "However, if you're paranoid, you can upload it manually using curl:\n"       \
 "  $ nbfc support --print-command\n"                                          \
 ""

#define CLIENT_XML2JSON_HELP_TEXT                                              \
  "Usage: nbfc xml2json FILE\n"                                                \
  "\n"                                                                         \
  "Convert an XML configuration file to JSON.\n"                               \
  "\n"                                                                         \
  "This command can be used to convert configurations from the original\n"     \
  "NBFC project into the NBFC-Linux format.\n"                                 \
  ""

#define CLIENT_FAQ_HELP_TEXT                                                   \
 "Usage: nbfc faq [-h]\n"                                                      \
 "\n"                                                                          \
 "Show the NBFC FAQ man page.\n"                                               \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 "\n"                                                                          \
 ""

#define CLIENT_RESET_EC_HELP_TEXT                                              \
 "Usage: nbfc reset-ec [-h]\n"                                                 \
 "\n"                                                                          \
 "Resets the embedded controller registers to their configured reset values.\n"\
 "\n"                                                                          \
 "This command is intended for use after nbfc_service has been killed\n"       \
 "unexpectedly, for example with SIGKILL, when the service has no opportunity\n"\
 "to reset the EC registers during shutdown.\n"                                \
 "\n"                                                                          \
 "INTERNAL COMMAND ONLY\n"                                                     \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_SUSPEND_HELP_TEXT                                               \
 "Usage: nbfc suspend [-h]\n"                                                  \
 "\n"                                                                          \
 "Sets the service to suspend mode.\n"                                         \
 "\n"                                                                          \
 "This command only has an effect if the configuration contains a\n"           \
 "RegisterWriteConfiguration with the WriteOccasion set to OnSuspend.\n"       \
 "In that case, those writes are executed, and the service will NOT perform\n" \
 "any further fan control until `nbfc resume` is invoked.\n"                   \
 "\n"                                                                          \
 "INTERNAL COMMAND ONLY\n"                                                     \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_RESUME_HELP_TEXT                                                \
 "Usage: nbfc resume [-h]\n"                                                   \
 "\n"                                                                          \
 "Resumes the service from suspend mode.\n"                                    \
 "\n"                                                                          \
 "INTERNAL COMMAND ONLY\n"                                                     \
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 ""

#define CLIENT_ADDON_HELP_TEXT                                                 \
 "Usage: nbfc addon (list | install) [OPTIONS...]\n"                           \
 "\n"                                                                          \
 "List and install addons.\n"                                                  \
 "\n"                                                                          \
 "  list\n"                                                                    \
 "    List available addons.\n"                                                \
 "\n"                                                                          \
 "  install NAME [--build-from-source] [--yes]\n"                              \
 "    Download and install the addon package for the current operating system.\n"\
 "\n"                                                                          \
 "Optional arguments:\n"                                                       \
 "  -h, --help            Show this help message and exit\n"                   \
 "  --build-from-source   Build and install a package from source\n"           \
 "  -y, --yes             Assume yes for all questions\n"                      \
 ""
