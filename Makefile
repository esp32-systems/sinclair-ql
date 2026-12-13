# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Top level makefile : builds or cleans every application
#       Date :      13th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#		make / make build 	compile every app for the board, and control
#		make control 		control.py into build/control, ready to run
#		make clean 			remove every app's build directory
#		make list 			show the apps that will be processed
#		make emulators		build every app for the PC (SDL3), into build/<app>, and control
#
# *******************************************************************************************

APPS := $(patsubst %/Makefile,%,$(wildcard source/apps/*/Makefile))

.PHONY: build compile clean list emulators control

build: control

build compile clean:
	@for app in $(APPS); do \
		echo "==== $$app : $@ ====" ; \
		$(MAKE) -C $$app $(if $(filter build,$@),compile,$@) || exit 1; \
	done

emulators: control
	@for app in $(APPS); do \
		echo "==== $$app : emulator ====" ; \
		$(MAKE) -C $$app emulator || exit 1; \
	done

control: build/control

build/control: source/scripts/control.py
	mkdir -p build
	cp $< $@
	chmod +x $@

list:
	@for app in $(APPS); do echo $$app; done
