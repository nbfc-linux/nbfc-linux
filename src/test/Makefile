all: \
	test_parse_numbers \
	test_range \
	test_file_utils \
	test_config_validation \
	test_model_config \
	test_acpi_call \
	test_aml_lexer \
	test_aml_analysis \
	fingerprint_current_firmware

LUA_CFLAGS = $(shell pkg-config --cflags lua5.4 || pkg-config --cflags lua)
LUA_LDLIBS = $(shell pkg-config --libs lua5.4 || pkg-config --libs lua)

test_parse_numbers: test_parse_numbers.c
	$(CC) -O2 test_parse_numbers.c -lm -o test_parse_numbers
	./test_parse_numbers

test_range: test_range.c
	$(CC) -O2 test_range.c -lm -o test_range
	./test_range

test_file_utils: test_file_utils.c
	$(CC) -O2 test_file_utils.c -o test_file_utils
	./test_file_utils

test_config_validation: test_config_validation.c
	$(CC) -O2 test_config_validation.c $(LUA_CFLAGS) $(LUA_LDLIBS) -ldl -o test_config_validation
	./test_config_validation ./01-Basic/01-missing-NotebookModel.json
	./test_config_validation ./01-Basic/02-missing-FanConfigurations.json
	./test_config_validation ./01-Basic/03-invalid-size-FanConfigurations.json
	./test_config_validation ./02-FanConfiguration/01-missing-Write-Field.json
	./test_config_validation ./02-FanConfiguration/02-WriteRegister-and-WriteAcpiMethod.json
	./test_config_validation ./02-FanConfiguration/03-missing-Read-Field.json
	./test_config_validation ./02-FanConfiguration/04-ReadRegister-and-ReadAcpiMethod.json
	./test_config_validation ./02-FanConfiguration/05-missing-MinSpeedValue.json
	./test_config_validation ./02-FanConfiguration/06-missing-MaxSpeedValue.json
	./test_config_validation ./02-FanConfiguration/07-MinSpeedValue-same-MaxSpeedValue.json
	./test_config_validation ./02-FanConfiguration/08-missing-MinSpeedValueRead.json
	./test_config_validation ./02-FanConfiguration/09-missing-MaxSpeedValueRead.json
	./test_config_validation ./02-FanConfiguration/10-MinSpeedValueRead-same-MaxSpeedValueRead.json
	./test_config_validation ./03-RegisterWriteConfiguration/01-WriteMode-Set/01-missing-Register.json
	./test_config_validation ./03-RegisterWriteConfiguration/01-WriteMode-Set/02-missing-Value.json
	./test_config_validation ./03-RegisterWriteConfiguration/01-WriteMode-Set/03-extra-AcpiMethod.json
	./test_config_validation ./03-RegisterWriteConfiguration/02-WriteMode-Call/01-missing-AcpiMethod.json
	./test_config_validation ./03-RegisterWriteConfiguration/02-WriteMode-Call/02-extra-Register.json
	./test_config_validation ./03-RegisterWriteConfiguration/02-WriteMode-Call/03-extra-Value.json
	./test_config_validation ./03-RegisterWriteConfiguration/03-ResetWriteMode-Set/01-missing-Register.json
	./test_config_validation ./03-RegisterWriteConfiguration/03-ResetWriteMode-Set/02-missing-ResetValue.json
	./test_config_validation ./03-RegisterWriteConfiguration/03-ResetWriteMode-Set/03-extra-ResetAcpiMethod.json
	./test_config_validation ./03-RegisterWriteConfiguration/04-ResetWriteMode-Call/01-missing-ResetAcpiMethod.json
	./test_config_validation ./03-RegisterWriteConfiguration/04-ResetWriteMode-Call/02-extra-Register.json
	./test_config_validation ./03-RegisterWriteConfiguration/04-ResetWriteMode-Call/03-extra-ResetValue.json
	./test_config_validation ./04-FanSpeedPercentageOverride/01-missing-FanSpeedPercentage.json
	./test_config_validation ./04-FanSpeedPercentageOverride/02-missing-FanSpeedValue.json
	./test_config_validation ./04-FanSpeedPercentageOverride/03-FanSpeedValue-less-0.json
	./test_config_validation ./04-FanSpeedPercentageOverride/04-FanSpeedValue-greater-65535.json
	./test_config_validation ./05-TemperatureThreshold/01-missing-DownThreshold.json
	./test_config_validation ./05-TemperatureThreshold/02-missing-UpThreshold.json
	./test_config_validation ./05-TemperatureThreshold/03-missing-FanSpeed.json
	./test_config_validation ./05-TemperatureThreshold/04-FanSpeed-less-zero.json
	./test_config_validation ./05-TemperatureThreshold/05-FanSpeed-greater-100.json
	./test_config_validation ./05-TemperatureThreshold/06-UpThreshold-less-DownThreshold.json

test_model_config: test_model_config.c
	$(CC) -O2 test_model_config.c -lm $(LUA_CFLAGS) $(LUA_LDLIBS) -ldl -o test_model_config

test_acpi_call: test_acpi_call.c
	$(CC) -O2 test_acpi_call.c -o test_acpi_call
	./test_acpi_call

test_aml_lexer: test_aml_lexer.c
	$(CC) -O2 test_aml_lexer.c -o test_aml_lexer
	./test_aml_lexer

DSDT.aml: DSDT.dsl
	iasl DSDT.dsl

test_aml_analysis: test_aml_analysis.c DSDT.aml
	$(CC) -O2 test_aml_analysis.c -o test_aml_analysis
	./test_aml_analysis

fingerprint_current_firmware: fingerprint_current_firmware.c
	$(CC) -O2 fingerprint_current_firmware.c -o fingerprint_current_firmware

clean:
	rm -f ./DSDT.aml
	rm -f ./test_aml_lexer
	rm -f ./test_aml_analysis
	rm -f ./test_acpi_call
	rm -f ./test_config_validation
	rm -f ./test_model_config
	rm -f ./test_parse_numbers
	rm -f ./test_range
	rm -f ./test_file_utils
	rm -f ./fingerprint_current_firmware
