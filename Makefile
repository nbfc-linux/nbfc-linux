version     = 1.3.0

PREFIX      = /usr

bindir			= $(PREFIX)/bin
confdir 		= /etc
datadir			= $(PREFIX)/share
libdir      = $(PREFIX)/lib
sysddir 		= $(PREFIX)/lib/systemd/system
mandir 			= $(PREFIX)/share/man
man1dir     = $(mandir)/man1
man5dir     = $(mandir)/man5
man7dir     = $(mandir)/man7
runstatedir	= /var/run
orcdir   		= $(confdir)/init.d
systemvdir  = $(confdir)/init.d
pmdir       = $(PREFIX)/lib/pm-utils
elogindir   = $(libdir)/elogind

INIT_SYSTEM = systemd # systemd, systemv, openrc

LUA_CFLAGS = $(shell pkg-config --cflags lua5.4 || pkg-config --cflags lua)
LUA_LDLIBS = $(shell pkg-config --libs lua5.4 || pkg-config --libs lua)
XML_CFLAGS = $(shell pkg-config --cflags libxml-2.0)
XML_LDLIBS = $(shell pkg-config --libs libxml-2.0)

ifeq ($(BUILD), debug)
	CFLAGS   = $(LUA_CFLAGS) $(XML_CFLAGS) -Og -g
else
	CPPFLAGS = -DNDEBUG
	CFLAGS   = $(LUA_CFLAGS) $(XML_CFLAGS) -Wall -Os -flto -fno-unwind-tables -fno-asynchronous-unwind-tables -fomit-frame-pointer
	LDFLAGS  = -s
endif

LDLIBS_CLIENT = -lm -lcurl -lcrypto $(LUA_LDLIBS) $(XML_LDLIBS) -ldl
LDLIBS_SERVICE = -lm $(LUA_LDLIBS) -ldl
LDLIBS_EC_PROBE = -lm $(LUA_LDLIBS) -ldl

override CPPFLAGS += \
	-DSYSCONFDIR=\"$(confdir)\"      \
	-DDATADIR=\"$(datadir)\"         \
	-DLIBDIR=\"$(libdir)\"         	 \
	-DRUNSTATEDIR=\"$(runstatedir)\" \
	-DVERSION=\"$(version)\"

CORE  = src/nbfc_service src/nbfc src/ec_probe
DOC   = doc/ec_probe.1 doc/nbfc.1 doc/nbfc_service.1 doc/nbfc_service.json.5 doc/nbfc.faq.7
SYSTEMD = etc/systemd/system/nbfc_service.service etc/systemd/system/nbfc-sleep-hook.service
OPEN_RC = etc/init.d/nbfc_service.openrc
SYSTEMV = etc/init.d/nbfc_service.systemv
SUSPEND = etc/elogind/system-sleep/99nbfc etc/pm/sleep.d/99nbfc
BASH_COMPLETION = completion/bash/ec_probe completion/bash/nbfc completion/bash/nbfc_service
FISH_COMPLETION = completion/fish/ec_probe.fish completion/fish/nbfc.fish completion/fish/nbfc_service.fish
ZSH_COMPLETION = completion/zsh/_ec_probe completion/zsh/_nbfc completion/zsh/_nbfc_service

all: deprecation_warning $(CORE) $(DOC) $(SYSTEMD) $(OPEN_RC) $(SYSTEMV) $(SUSPEND) $(BASH_COMPLETION) $(FISH_COMPLETION) $(ZSH_COMPLETION)

install-core: $(CORE)
	install -Dm 755 src/make_archive.sh $(DESTDIR)$(libdir)/nbfc/make_archive.sh
	install -Dm 755 src/make_graph.py   $(DESTDIR)$(libdir)/nbfc/make_graph.py
	install -Dm 755 src/nbfc_service    $(DESTDIR)$(bindir)/nbfc_service
	install -Dm 755 src/ec_probe        $(DESTDIR)$(bindir)/ec_probe
	install -Dm 755 src/nbfc            $(DESTDIR)$(bindir)/nbfc

REPLACE_VARS = sed \
	-e 's|@BINDIR@|$(bindir)|g'           \
	-e 's|@DATADIR@|$(datadir)|g'         \
	-e 's|@LIBDIR@|$(libdir)|g'           \
	-e 's|@SYSCONFDIR@|$(confdir)|g'      \
	-e 's|@RUNSTATEDIR@|$(runstatedir)|g' \
	-e 's|@VERSION@|$(version)|g'

# Documentation ###############################################################
doc/ec_probe.1: doc/ec_probe.1.in
	$(REPLACE_VARS) < $< > $@

doc/nbfc.1: doc/nbfc.1.in
	$(REPLACE_VARS) < $< > $@

doc/nbfc_service.1: doc/nbfc_service.1.in
	$(REPLACE_VARS) < $< > $@

doc/nbfc_service.json.5: doc/nbfc_service.json.5.in
	$(REPLACE_VARS) < $< > $@

doc/nbfc.faq.7: doc/nbfc.faq.7.in
	$(REPLACE_VARS) < $< > $@

# BASH completion files #######################################################
completion/bash/ec_probe: completion/bash/ec_probe.in
	$(REPLACE_VARS) < $< > $@

completion/bash/nbfc: completion/bash/nbfc.in
	$(REPLACE_VARS) < $< > $@

completion/bash/nbfc_service: completion/bash/nbfc_service.in
	$(REPLACE_VARS) < $< > $@

# FISH completion files #######################################################
completion/fish/ec_probe.fish: completion/fish/ec_probe.fish.in
	$(REPLACE_VARS) < $< > $@

completion/fish/nbfc.fish: completion/fish/nbfc.fish.in
	$(REPLACE_VARS) < $< > $@

completion/fish/nbfc_service.fish: completion/fish/nbfc_service.fish.in
	$(REPLACE_VARS) < $< > $@

# ZSH completion files ########################################################
completion/zsh/_ec_probe: completion/zsh/_ec_probe.in
	$(REPLACE_VARS) < $< > $@

completion/zsh/_nbfc: completion/zsh/_nbfc.in
	$(REPLACE_VARS) < $< > $@

completion/zsh/_nbfc_service: completion/zsh/_nbfc_service.in
	$(REPLACE_VARS) < $< > $@

# Systemd service and hook files ##############################################
etc/systemd/system/nbfc_service.service: etc/systemd/system/nbfc_service.service.in
	$(REPLACE_VARS) < $< > $@

etc/systemd/system/nbfc-sleep-hook.service: etc/systemd/system/nbfc-sleep-hook.service.in
	$(REPLACE_VARS) < $< > $@

# OpenRC service file #########################################################
etc/init.d/nbfc_service.openrc: etc/init.d/nbfc_service.openrc.in
	$(REPLACE_VARS) < $< > $@

# SystemV service file ########################################################
etc/init.d/nbfc_service.systemv: etc/init.d/nbfc_service.systemv.in
	$(REPLACE_VARS) < $< > $@

# elogind and pm-utils hook files #############################################
etc/elogind/system-sleep/99nbfc: etc/elogind/system-sleep/99nbfc.in
	$(REPLACE_VARS) < $< > $@

etc/pm/sleep.d/99nbfc: etc/pm/sleep.d/99nbfc.in
	$(REPLACE_VARS) < $< > $@

install-configs:
	# /usr/local/etc/nbfc
	mkdir -p $(DESTDIR)$(confdir)/nbfc
	
	# /usr/local/share/nbfc/configs
	mkdir -p $(DESTDIR)$(datadir)/nbfc/configs
	cp share/nbfc/model_support.json $(DESTDIR)$(datadir)/nbfc
	cp -r share/nbfc/configs/* $(DESTDIR)$(datadir)/nbfc/configs

install-systemd: $(SYSTEMD)
	# /usr/local/lib/systemd/system
	install -Dm 644 etc/systemd/system/nbfc_service.service     $(DESTDIR)$(sysddir)/nbfc_service.service
	install -Dm 644 etc/systemd/system/nbfc-sleep-hook.service  $(DESTDIR)$(sysddir)/nbfc-sleep-hook.service

install-openrc: $(OPEN_RC) $(SUSPEND)
	# /usr/local/etc/init.d
	install -Dm 755 etc/init.d/nbfc_service.openrc		 $(DESTDIR)$(orcdir)/nbfc_service
	install -Dm 755 etc/elogind/system-sleep/99nbfc  $(DESTDIR)$(elogindir)/system-sleep/99nbfc
	install -Dm 755 etc/pm/sleep.d/99nbfc            $(DESTDIR)$(pmdir)/sleep.d/99nbfc

install-systemv: $(SYSTEMV) $(SUSPEND)
	# /usr/local/etc/init.d
	install -Dm 755 etc/init.d/nbfc_service.systemv	 $(DESTDIR)$(systemvdir)/nbfc_service
	install -Dm 755 etc/elogind/system-sleep/99nbfc  $(DESTDIR)$(elogindir)/system-sleep/99nbfc
	install -Dm 755 etc/pm/sleep.d/99nbfc            $(DESTDIR)$(pmdir)/sleep.d/99nbfc

install-docs: $(DOC)
	install -Dm 644 doc/ec_probe.1           $(DESTDIR)$(man1dir)/ec_probe.1
	install -Dm 644 doc/nbfc.1               $(DESTDIR)$(man1dir)/nbfc.1
	install -Dm 644 doc/nbfc_service.1       $(DESTDIR)$(man1dir)/nbfc_service.1
	install -Dm 644 doc/nbfc_service.json.5  $(DESTDIR)$(man5dir)/nbfc_service.json.5
	install -Dm 644 doc/nbfc.faq.7           $(DESTDIR)$(man7dir)/nbfc.faq.7

install-completion: $(BASH_COMPLETION) $(FISH_COMPLETION) $(ZSH_COMPLETION)
	# ZSH
	install -Dm 644 completion/zsh/_nbfc               $(DESTDIR)$(datadir)/zsh/site-functions/_nbfc
	install -Dm 644 completion/zsh/_nbfc_service       $(DESTDIR)$(datadir)/zsh/site-functions/_nbfc_service
	install -Dm 644 completion/zsh/_ec_probe           $(DESTDIR)$(datadir)/zsh/site-functions/_ec_probe
	# BASH	
	install -Dm 644 completion/bash/nbfc               $(DESTDIR)$(datadir)/bash-completion/completions/nbfc
	install -Dm 644 completion/bash/nbfc_service       $(DESTDIR)$(datadir)/bash-completion/completions/nbfc_service
	install -Dm 644 completion/bash/ec_probe           $(DESTDIR)$(datadir)/bash-completion/completions/ec_probe
	# FISH	
	install -Dm 644 completion/fish/nbfc.fish          $(DESTDIR)$(datadir)/fish/vendor_completions.d/nbfc.fish
	install -Dm 644 completion/fish/nbfc_service.fish  $(DESTDIR)$(datadir)/fish/vendor_completions.d/nbfc_service.fish
	install -Dm 644 completion/fish/ec_probe.fish      $(DESTDIR)$(datadir)/fish/vendor_completions.d/ec_probe.fish

install: install-core install-configs install-$(INIT_SYSTEM) install-docs install-completion

uninstall:
	# Binaries
	rm -f $(DESTDIR)$(bindir)/nbfc
	rm -f $(DESTDIR)$(bindir)/nbfc_service
	rm -f $(DESTDIR)$(bindir)/ec_probe
	
	# Helper programs
	rm -f $(DESTDIR)$(libdir)/nbfc/make_archive.sh
	rm -f $(DESTDIR)$(libdir)/nbfc/make_graph.py
	
	# /usr/local/lib/systemd/system
	rm -f $(DESTDIR)$(sysddir)/nbfc-sleep-hook.service
	rm -f $(DESTDIR)$(sysddir)/nbfc_service.service
	
	# /usr/local/lib/elogind
	rm -f $(DESTDIR)$(elogindir)/system-sleep/99nbfc
	
	# /usr/local/lib/pm-utils
	rm -f $(DESTDIR)$(pmdir)/sleep.d/99nbfc
	
	# /usr/local/etc/init.d
	rm -f $(DESTDIR)$(orcdir)/nbfc_service
	
	# /usr/local/etc/init.d
	rm -f $(DESTDIR)$(systemvdir)/nbfc_service
	
	# /usr/local/share/nbfc/configs
	rm -rf $(DESTDIR)$(datadir)/nbfc
	
	# /usr/local/etc/nbfc
	rm -rf $(DESTDIR)$(confdir)/nbfc
	
	# Documentation
	rm -f $(DESTDIR)$(man1dir)/ec_probe.1
	rm -f $(DESTDIR)$(man1dir)/nbfc.1
	rm -f $(DESTDIR)$(man1dir)/nbfc_service.1
	rm -f $(DESTDIR)$(man5dir)/nbfc_service.json.5
	rm -f $(DESTDIR)$(man7dir)/nbfc.faq.7
	
	# Completion
	rm -f $(DESTDIR)$(datadir)/zsh/site-functions/_nbfc
	rm -f $(DESTDIR)$(datadir)/zsh/site-functions/_nbfc_service
	rm -f $(DESTDIR)$(datadir)/zsh/site-functions/_ec_probe
	
	rm -f $(DESTDIR)$(datadir)/bash-completion/completions/nbfc
	rm -f $(DESTDIR)$(datadir)/bash-completion/completions/nbfc_service
	rm -f $(DESTDIR)$(datadir)/bash-completion/completions/ec_probe
	 
	rm -f $(DESTDIR)$(datadir)/fish/vendor_completions.d/nbfc.fish
	rm -f $(DESTDIR)$(datadir)/fish/vendor_completions.d/nbfc_service.fish
	rm -f $(DESTDIR)$(datadir)/fish/vendor_completions.d/ec_probe.fish

clean:
	rm -rf __pycache__
	rm -f $(CORE) src/*.o
	rm -f $(BASH_COMPLETION) $(FISH_COMPLETION) $(ZSH_COMPLETION)
	rm -f $(SYSTEMD) $(OPEN_RC) $(SYSTEMV) $(SUSPEND)
	rm -f $(DOC)

clean-all:
	rm -f config.guess config.log config.status config.sub configure configure~

# =============================================================================
# Binaries ====================================================================
# =============================================================================

src/nbfc_service: \
	src/acpi_call.h src/acpi_call.c \
	src/buffer.h src/buffer.c \
	src/build.c \
	src/config.h \
	src/dmi.h src/dmi.c \
	src/ec.h src/ec.c \
	src/ec_available.h \
	src/ec_debug.h src/ec_debug.c \
	src/ec_dummy.h src/ec_dummy.c \
	src/ec_linux.c src/ec_linux.h \
	src/ec_sys_linux.c src/ec_sys_linux.h \
	src/error.c src/error.h \
	src/fan.c src/fan.h \
	src/fan_temperature_control.h \
	src/fan_temperature_control.c \
	src/file_utils.c src/file_utils.h \
	src/fs_sensors.c src/fs_sensors.h \
	src/generated/model_config.generated.c \
	src/generated/model_config.generated.h \
	src/hardware_check.h src/hardware_check.c \
	src/help/nbfc_service.help.h \
	src/io_utils.c src/io_utils.h \
	src/log.h src/log.c \
	src/lua_bindings.h src/lua_bindings.c \
	src/macros.h \
	src/main.c \
	src/memory.c src/memory.h \
	src/mkdir_p.c src/mkdir_p.h \
	src/model_config.c src/model_config.h \
	src/nbfc.h \
	src/nvidia.h src/nvidia.c \
	src/nxjson.c src/nxjson.h \
	src/nxjson_memory.c src/nxjson_memory.h \
	src/nxjson_utils.h \
	src/nxjson_write.c src/nxjson_write.h \
	src/pidfile.c src/pidfile.h \
	src/process.h src/process.c \
	src/program_name.h src/program_name.c \
	src/protocol.c src/protocol.h \
	src/register_write_configuration_utils.c src/register_write_configuration_utils.h \
	src/server.c src/server.h \
	src/service.c src/service.h \
	src/service_config.c src/service_config.h \
	src/service_state.c src/service_state.h \
	src/sponsor.c src/sponsor.h \
	src/str_functions.c src/str_functions.h \
	src/temperature_filter.c src/temperature_filter.h \
	src/temperature_threshold_manager.c src/temperature_threshold_manager.h \
	src/trace.c src/trace.h \
	src/vfio.c src/vfio.h
	$(CC) $(CPPFLAGS) $(CFLAGS) src/build.c -o src/nbfc_service $(LDLIBS_SERVICE) $(LDFLAGS)

src/ec_probe: \
	src/acpi_call.h src/acpi_call.c \
	src/buffer.h src/buffer.c \
	src/cli99.h src/cli99.c \
	src/client/check_root.h \
	src/config.h \
	src/console.h \
	src/ec.c src/ec.h \
	src/ec_dummy.c src/ec_dummy.h \
	src/ec_probe.c \
	src/ec_linux.c src/ec_linux.h \
	src/ec_sys_linux.h src/ec_sys_linux.c \
	src/error.h src/error.c \
	src/file_utils.h src/file_utils.c \
	src/fs_sensors.h src/fs_sensors.c \
	src/help/ec_probe.help.h \
	src/io_utils.c src/io_utils.h \
	src/log.h src/log.c \
	src/lua_bindings.h src/lua_bindings.c \
	src/macros.h \
	src/memory.h src/memory.c \
	src/model_config.h src/model_config.c \
	src/nbfc.h \
	src/nvidia.h src/nvidia.c \
	src/nxjson.h src/nxjson.c \
	src/nxjson_memory.h src/nxjson_memory.c \
	src/parse_double.h \
	src/parse_number.h \
	src/parse_unumber.h \
	src/probe/cmd_acpi_call.c \
	src/probe/cmd_dump_watch.c \
	src/probe/cmd_lua.c \
	src/probe/cmd_monitor.c \
	src/probe/cmd_probe.c \
	src/probe/cmd_read_write.c \
	src/probe/cmd_shell.c \
	src/probe/map.c \
	src/process.h src/process.c \
	src/program_name.h src/program_name.c \
	src/range.h src/range.c \
	src/spearman.h src/spearman.c \
	src/sleep.h \
	src/str_functions.h src/str_functions.c \
	src/to_binary.h \
	src/trace.h src/trace.c \
	src/vfio.h src/vfio.c
	$(CC) $(CPPFLAGS) $(CFLAGS) src/ec_probe.c -o src/ec_probe $(LDLIBS_EC_PROBE) $(LDFLAGS)

src/nbfc: \
	src/config.h \
	src/cli99.h src/cli99.c \
	src/client.c \
	src/client/check_root.h \
	src/client/client_global.h \
	src/client/cmd_acpi_dump.c \
	src/client/cmd_addon.c \
	src/client/cmd_config.c \
	src/client/cmd_misc.c \
	src/client/cmd_rate_config.c \
	src/client/cmd_reset_ec.c \
	src/client/cmd_sensors.c \
	src/client/cmd_set.c \
	src/client/cmd_show_variable.c \
	src/client/cmd_start_stop.c \
	src/client/cmd_status.c \
	src/client/cmd_support.c \
	src/client/cmd_suspend_resume.c \
	src/client/cmd_test_config.c \
	src/client/cmd_update.c \
	src/client/cmd_warranty.c \
	src/client/cmd_xml2json.c \
	src/client/config_files.c \
	src/client/config_files.h \
	src/client/curl_utils.h \
	src/client/curl_utils.c \
	src/client/service_control.c \
	src/client/service_control.h \
	src/acpi_analysis.h src/acpi_analysis.c \
	src/aml_analysis.h src/aml_analysis.c \
	src/aml_lexer.h src/aml_lexer.c \
	src/aml_parser.h src/aml_parser.c \
	src/config_analysis.h src/config_analysis.c \
	src/config_rating.h src/config_rating.c \
	src/config_rating_rules.h src/config_rating_rules.c \
	src/dmi.h src/dmi.c \
	src/ec.h src/ec.c \
	src/ec_cache.h src/ec_cache.c \
	src/ec_linux.h src/ec_linux.c \
	src/ec_sys_linux.h src/ec_sys_linux.c \
	src/error.h src/error.c \
	src/file_utils.c src/file_utils.h \
	src/help/ec_probe.help.h \
	src/io_utils.c src/io_utils.h \
	src/log.h src/log.c \
	src/lua_bindings.h src/lua_bindings.c \
	src/mkdir_p.c src/mkdir_p.h \
	src/model_config_to_json.c src/model_config_to_json.h \
	src/model_config_utils.c src/model_config_utils.h \
	src/protocol.c src/protocol.h \
	src/nxjson.c src/nxjson.h \
	src/nxjson_utils.h \
	src/nxjson_write.c src/nxjson_write.h \
	src/nbfc.h \
	src/process.h src/process.c \
	src/program_name.h src/program_name.c \
	src/regex_utils.h src/regex_utils.c \
	src/register_write_configuration_utils.c src/register_write_configuration_utils.h \
	src/spearman.c src/spearman.h \
	src/str_functions.c \
	src/str_functions.h \
	src/stress.c src/stress.h \
	src/vfio.c src/vfio.h \
	src/xml2json.h src/xml2json.c
	$(CC) $(CPPFLAGS) $(CFLAGS) src/client.c -o src/nbfc $(LDLIBS_CLIENT) $(LDFLAGS)

src/generated/: .force
	mkdir -p src/generated
	./tools/config.py source > src/generated/model_config.generated.c
	./tools/config.py header > src/generated/model_config.generated.h
	./tools/config_rating_rules.py v1 > endpoints/config_rating_rules_v1.json
	./tools/config_rating_rules.py v2 > endpoints/config_rating_rules_v2.json
	./tools/config_rating_rules.py c_code > src/generated/config_rating_rules_default.h

# =============================================================================
# Documentation ===============================================================
# =============================================================================

doc: doc/ec_probe.1 doc/nbfc.1 doc/nbfc_service.1 doc/nbfc_service.json.5 doc/nbfc.faq.7
	pandoc -f man -t markdown doc/ec_probe.1 					> doc/ec_probe.1.md
	pandoc -f man -t markdown doc/nbfc.1 							> doc/nbfc.1.md
	pandoc -f man -t markdown doc/nbfc_service.1 			> doc/nbfc_service.1.md
	pandoc -f man -t markdown doc/nbfc_service.json.5 > doc/nbfc_service.json.5.md
	pandoc -f man -t markdown doc/nbfc.faq.7          > doc/nbfc.faq.7.md
	
	pandoc -f man -t html doc/ec_probe.1 					> doc/ec_probe.1.html
	pandoc -f man -t html doc/nbfc.1 							> doc/nbfc.1.html
	pandoc -f man -t html doc/nbfc_service.1 			> doc/nbfc_service.1.html
	pandoc -f man -t html doc/nbfc_service.json.5 > doc/nbfc_service.json.5.html
	pandoc -f man -t html doc/nbfc.faq.7          > doc/nbfc.faq.7.html

deprecation_warning:
	@echo
	@echo =======================================================================
	@echo This Makefile is deprecated. Use ./configure for future builds!
	@echo =======================================================================
	@echo

.force:
	# force building targets
