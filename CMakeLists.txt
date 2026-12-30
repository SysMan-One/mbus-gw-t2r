#++
#	FACILITY: A yet another gateway for MODBUS (TCP to RTU)
#
#	AUTHOR: StarLet Squad and Ruslan R. Laishev (AKA: BadAss sysman)
#
#	CREATION DATE: 10-SEP-2025
#
#	MODIFICATION HISTORY:
#
#	25-AUG-2026	RRL	X.00-04: Diagnostic options are ON for any build type;
#				added ASAN build type;
#				fixed CMAKE_HOST_SYSTEM_PROCESSOR -> CMAKE_SYSTEM_PROCESSOR (cross-building);
#				fixed order of cmake_minimum_required()/project().
#
#	25-AUG-2026	RRL	X.00-06ECO01: The User Guides are delivered as the DEC/VSI-styled PDFs too
#				(docs/UserGuide_EN.pdf, docs/UserGuide_RU.pdf, the generator is
#				docs/make_userguide_pdf.py); both are installed with the docs.
#
#	25-AUG-2026	RRL	X.00-08: The musl C library builds are supported: added the toolchain file
#				cmake/musl.cmake (the kernel headers are appended by -idirafter, so the
#				musl ones always win); the library directory reported by pkg-config is
#				given to the linker explicitly - a libconfig installed to a non-standard
#				prefix was not found at the link time.
#
#	25-AUG-2026	RRL	X.00-07ECO04: README is delivered in two languages (README.md +
#				README_RU.md), both are installed with the docs.
#
#	25-AUG-2026	RRL	X.00-06: The bilingual (EN + RU) User Guide is installed with the docs.
#
#	25-AUG-2026	RRL	X.00-05ECO01: Removed the obsolete modbus-t2r_startup.sh (referenced the
#				pre-package layout); a service management is a matter of a systemd unit
#				of the target system.
#
#	25-AUG-2026	RRL	X.00-05: The 3rdparty/ submodules are gone - the StarLet set is consumed
#				as an installed package now: find_package(StarLet) + StarLet::starlet;
#				added the <install> and <uninstall> targets: the binary goes to sbin/,
#				the configuration examples - to etc/mbusgw-t2r/ (the existing files
#				are never overwritten), the docs - to share/doc/mbusgw-t2r/.
#
#	14-OCT-2026	RRL	X.00-09: The default installation prefix is /opt/mbusgw-t2r (a
#				self-contained tree: sbin/, etc/, share/doc/mbusgw-t2r/); an explicit
#				-DCMAKE_INSTALL_PREFIX=... still works as before. Under /opt/ the
#				configuration goes to <prefix>/etc/ - not to the GNUInstallDirs'
#				/etc/opt/<prefix>/. Fixed the doubled DESTDIR in the configuration
#				files path (file (INSTALL) prepends DESTDIR by itself).
#
#	14-OCT-2026	RRL	X.00-10: contrib/99-ftdi-latency.rules (the FTDI latency_timer = 1 msec udev
#				rule) is installed with the docs.
#
#	14-OCT-2026	RRL	X.00-12ECO03: The package has a version: project(... VERSION) is taken from
#				__REV__ of src/t2r_main.c (REV 00.12.03 -> VERSION 0.12.3).
#
#	28-OCT-2026	RRL	X.00-13ECO04: libconfig is linked statically by default (T2R_STATIC_LIBCONFIG):
#				one package runs on any distro, whatever its libconfig.so.N (noble has
#				libconfig9, trixie - libconfig11); -DT2R_STATIC_LIBCONFIG=OFF links the
#				shared one as before.
#
#	28-OCT-2026	RRL	X.00-13ECO05: The .deb package by CPack (cpack -G DEB): the systemd unit
#				contrib/mbusgw-t2r.service (installed disabled, T2R_SYSTEMD_UNIT), the
#				configuration files are conffiles; built by .github/workflows/release.yml.
#
#	28-OCT-2026	RRL	X.00-13ECO06: The .deb of a cross build: T2R_DEB_ARCH names the Debian
#				architecture of the package (mipsel, mips64el; armhf, mips later) - CPack takes the one of
#				the build host otherwise. The OpenWrt packages are built from openwrt/.
#
#	04-NOV-2026	CLD	The .rpm package by CPack (cpack -G RPM; cmake/rpm/): the same layout as
#				of the .deb, the configuration files are %config(noreplace), the scriptlets
#				are those of the .deb; T2R_RPM_ARCH names the rpm architecture of a cross
#				build (armv7hl, mips, mipsel, mips64el); T2R_DEB_SHLIBDEPS=OFF for the .deb
#				of mips (no libc6:mips in Debian 12). The version/ident are not changed.
#
#	06-NOV-2026	CLD	V.01-01: The control utility mbus-ctl (src/mbus_ctl.c) is built and installed
#				next to the gateway (sbin/), the gateway got the module src/t2r_ctl.c (the
#				control channel); the .deb gets mbus-ctl by the same install() rule.
#				The package (T2R_SYSTEMD_UNIT) adds the symlink /usr/sbin/mbus-ctl, so that the
#				utility is in PATH.
#
#	07-NOV-2026	CLD	V.01-01: src/t2r_ctlproto.h - the AVProto TLV protocol of the control channel,
#				shared by the gateway and mbus-ctl.
#
#	21-NOV-2026	CLD	V.01-01ECO03: The systemd unit is made from contrib/mbusgw-t2r.service.in by
#				configure_file(): its ExecStart=/ExecReload= follow the installation
#				prefix - with -DCMAKE_INSTALL_PREFIX=/usr/local it started a missing
#				/opt/mbusgw-t2r/sbin/mbusgw-t2r. The default prefix gives the same unit.
#				With the prefix /usr there is no symlink /usr/sbin/mbus-ctl: it replaced
#				the utility itself by a link to itself.
#
#	21-NOV-2026	CLD	The branch of the .rpm merged: the .rpm takes the unit made by configure_file()
#				(as the .deb); the link /usr/sbin/mbus-ctl is a plain file of the .rpm
#				(not %config), /usr/sbin belongs to filesystem.
#
#	USAGE (see README.md for the whole installation sequence):
#		$ mkdir ./build && cd ./build
#		$ cmake ../ -DCMAKE_BUILD_TYPE=Release
#		$ make -s
#		$ sudo make install
#		$ sudo make uninstall
#
#	The .deb package (see .github/workflows/release.yml):
#		$ cmake ../ -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DT2R_SYSTEMD_UNIT=ON
#		$ make -s && cpack -G DEB
#
#	The .rpm package (needs rpmbuild; -DT2R_RPM_ARCH=<arch> for a cross build):
#		$ cmake ../ -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DT2R_SYSTEMD_UNIT=ON
#		$ make -s && cpack -G RPM
#
#	The OpenWrt packages (.ipk, .apk): the feed openwrt/, see README.md.
#
#	22-NOV-2026	CLD	V.01-03: yaLIBCFG (find_package(yaLIBCFG), static, the StarLet family) reads the
#				settings file instead of libconfig: pkg-config, T2R_STATIC_LIBCONFIG and the library
#				directories of libconfig are gone; the .rpm license is Apache-2.0 only (NOTICE).
#
#	22-NOV-2026	CLD	V.01-03ECO01: yaLIBCFG 1.3 (X.01-03) at least - a number with a leading zero is octal;
#				the builds take X.01-03ECO01.
#
#	23-NOV-2026	CLD	V.01-04: yaLIBCFG 1.4 (X.01-04) at least - CFG$M_FALLBACK, cfg$diagcount(); the builds
#				take X.01-04.
#
#	23-NOV-2026	CLD	V.01-04ECO01: the DEB and RPM packages in the system paths (the prefix /usr, the
#				settings in /etc/mbusgw-t2r), man pages, the Debian changelog and copyright (PR #5);
#				the package release is 1 again with the new version 1.4.1.
#
#	23-NOV-2026	CLD	V.01-04ECO02: the .deb maintainer scripts as dh_installsystemd (cmake/deb/).
#
#	23-NOV-2026	CLD	V.01-04ECO03: the package version 1.4.3 (t2r_main.c, no change here).
#
#	25-NOV-2026	CLD	V.01-04ECO04: the package version 1.4.4 (t2r_main.c, no change here).
#
#	25-NOV-2026	CLD	V.01-04ECO05: the package version 1.4.5 (t2r_main.c, no change here).
#
#	25-NOV-2026	CLD	V.01-04ECO06: the package version 1.4.6 (t2r_main.c, no change here).
#
#	25-NOV-2026	CLD	V.01-04ECO07: the package version 1.4.7 (t2r_main.c, no change here).
#
#	29-NOV-2026	CLD	V.01-04ECO08: StarLet 1.9.1 at least (find_package, before yaLIBCFG: its find_dependency()
#				took an older StarLet first in CMAKE_PREFIX_PATH): <chars>, <bind> and the connection
#				selector of mbus-ctl are parsed by its $SCAN_FAO; the CTest tests t2r_parse and
#				mbus_ctl_sel (T2R_TESTS, ON by default) compare the old parse code with the new one.
#
#	29-NOV-2026	CLD	MBUS-CTL V.01-04ECO10: the CTest test mbus_ctl_str - s_str() of mbus-ctl cuts a text of the
#				buffer size or longer to fit its NUL.
#
#	30-NOV-2026	CLD	V.01-04ECO10: the package version 1.4.10 (t2r_main.c, no change here).
#
#	01-DEC-2026	CLD	V.01-04ECO11: the package version 1.4.11 (t2r_main.c, no change here).
#
#	02-DEC-2026	CLD	V.01-04ECO12: the package version 1.4.12 (t2r_main.c, no change here).
#
#	03-DEC-2026	CLD	V.01-04ECO13: the package version 1.4.13 (t2r_main.c, no change here).
#
#	04-DEC-2026	CLD	V.01-05: the package version 1.5.0 (t2r_main.c, no change here).
#
#	07-DEC-2026	RRL	V.01-05ECO01: StarLet 1.9.2 at least - the speed of <chars> is checked by its 64-bit
#				$ISINRANGE (TheWorks 49-125); the package version 1.5.1 (t2r_main.c).
#
#	08-DEC-2026	CLD	V.01-05ECO02: the package version 1.5.2 - the packages install the GMAC TX checksum
#				rule contrib/98-napi-gmac-txcsum.rules as /usr/lib/udev/rules.d/98-mbusgw-t2r-gmac-txcsum.rules
#				(T2R_UDEV_GMAC_TXCSUM, by default as T2R_SYSTEMD_UNIT at the first configure); postinst/%post apply it to the interfaces
#				of rk_gmac-dwmac at once; the .deb recommends, the .rpm suggests ethtool (TheWorks 49-124);
#				README.md: the text lost by 6c4dcab is back (with the StarLet 1.9.2 of ECO01).
#
#	29-DEC-2026	CLD	V.01-06: the request pool (<workers>) and the MQTT channel: src/t2r_mqtt.c, T2R_MQTT (AUTO/ON/OFF)
#				links libmosquitto when it is found (T2R_MQTT_MOSQUITTO).
#
#	29-DEC-2026	CLD	V.01-06 (cont.): the packages with the MQTT channel depend on libmosquitto: the .deb by
#				dpkg-shlibdeps, or "libmosquitto1 (>= 2.0)" with T2R_DEB_SHLIBDEPS=OFF; the .rpm requires
#				libmosquitto.so.1 (its soname, the dependency scan is off).
#	30-DEC-2026	CLD	V.01-06 (cont.): macOS hosts - src/t2r_host.c (T2R-HOST), no librt there.
#--

cmake_minimum_required (VERSION 3.10)
cmake_policy(SET CMP0048 NEW)

include(CMakePrintHelpers)
include(CheckSymbolExists)



#
#   The package version is taken from __REV__ of the head module (src/t2r_main.c): the IDENT/REV
#   pair is the single source of the revision, X.00-12ECO03 -> REV 00.12.03 -> VERSION 0.12.3.
#
file (STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/src/t2r_main.c" T2R_REV_LINE REGEX "^#define[ \t]+__REV__[ \t]+\"[0-9.]+\"")
string (REGEX REPLACE ".*\"([0-9]+)\.([0-9]+)\.([0-9]+)\".*" "\\1;\\2;\\3" T2R_REV_LIST "${T2R_REV_LINE}")
list (LENGTH T2R_REV_LIST T2R_REV_N)
if (NOT T2R_REV_N EQUAL 3)
	message (FATAL_ERROR "Cannot get __REV__ from src/t2r_main.c: <${T2R_REV_LINE}>")
endif ()
list (GET T2R_REV_LIST 0 T2R_REV_MAJOR)
list (GET T2R_REV_LIST 1 T2R_REV_MINOR)
list (GET T2R_REV_LIST 2 T2R_REV_ECO)
math (EXPR T2R_REV_MAJOR "${T2R_REV_MAJOR}")				# "00" -> "0"
math (EXPR T2R_REV_MINOR "${T2R_REV_MINOR}")
math (EXPR T2R_REV_ECO "${T2R_REV_ECO}")

project(mbusgw-t2r VERSION ${T2R_REV_MAJOR}.${T2R_REV_MINOR}.${T2R_REV_ECO} LANGUAGES C)
message (STATUS "mbusgw-t2r package version: ${PROJECT_VERSION}")

#
#   GNUInstallDirs uses /usr/local for a manual installation and /etc for a /usr installation.
#
include(GNUInstallDirs)							# Must follow project(): needs the compiler info
set ( CMAKE_VERBOSE_MAKEFILE ON )
set ( CMAKE_COLOR_MAKEFILE   ON )

#
#   StarLet first: yaLIBCFG finds it too (find_dependency(StarLet 1.7)), and the first one found makes the
#   imported target StarLet::starlet - an older StarLet earlier in CMAKE_PREFIX_PATH would win otherwise.
#
find_package(StarLet 1.9.2 REQUIRED)					# The installed UTILITY$ROUTINES package,
									# see README.md how to install it; 1.9.2 at least:
									# <chars>, <bind> and the selector of mbus-ctl are
									# parsed by its $SCAN_FAO (1.9.1, V.01-04ECO08), the
									# 64-bit $ISINRANGE (1.9.2, V.01-05ECO01)
message (STATUS "StarLet: ${StarLet_VERSION} from ${StarLet_DIR}")

#
#   yaLIBCFG - the settings file (the libconfig syntax, a schema, the positional diagnostics): a
#   static library of the StarLet family, found as StarLet is (CMAKE_PREFIX_PATH); see README.md.
#
find_package(yaLIBCFG 1.4 REQUIRED CONFIG)				# X.01-04: CFG$M_FALLBACK, cfg$diagcount(); octal numbers since X.01-03
message (STATUS "yaLIBCFG: ${yaLIBCFG_VERSION} from ${yaLIBCFG_DIR}")



set ( T2R_TARGET        "mbusgw-t2r" )

add_definitions( -D__ARCH__NAME__="${CMAKE_SYSTEM_PROCESSOR}" )		# NOT ..._HOST_..., see cross-building
add_definitions( -D_REENTRANT=1 )
cmake_print_variables(CMAKE_CURRENT_SOURCE_DIR)


add_compile_options(							# Diagnostic is ON for any build type
	-Wall -Wextra -Wformat=2
	-Werror=format
	-Werror=return-type
	-Werror=implicit-function-declaration
	-Wno-unused-parameter
	-Wno-missing-braces						# The StarLet's $ASCINI/OPTS_NULL macro style
)

string(TOLOWER "${CMAKE_BUILD_TYPE}" build_type)			# Additional definitons for DEBUG builds
if (build_type STREQUAL debug)
	add_definitions( -D_DEBUG=1 -D__TRACE__=1 )
	add_compile_options( -g3 -O0 -fno-omit-frame-pointer )
endif()

#
#   An additional build type with the run-time checking of memory access and UB:
#	$ cmake ../ -DCMAKE_BUILD_TYPE=Asan
#
if (build_type STREQUAL asan)
	add_definitions( -D_DEBUG=1 -D__TRACE__=1 )
	add_compile_options( -g3 -O1 -fsanitize=address,undefined -fno-omit-frame-pointer )
	add_link_options( -fsanitize=address,undefined )
endif()


check_symbol_exists(TIOCSRS485 sys/ioctl.h HAVE_TIOCRS485)
if(HAVE_TIOCRS485)
    add_definitions(-DHAVE_TIOCRS485)
endif()


include_directories (
	src/
)

set ( T2R_SOURCES                                               # TOOTOO Router
	src/t2r_defs.h
	src/t2r_msgs.h
	src/t2r_net.c
	src/t2r_tty.c
	src/t2r_main.c
	src/t2r_modbus.h
	src/t2r_modbus.c
	src/t2r_ctl.c
	src/t2r_mqtt.c
	src/t2r_host.h
	src/t2r_host.c
	src/t2r_ctlproto.h
)


if ( APPLE )								# librt: in libSystem on macOS
	set (T2R_LIBRT "")
else ()
	set (T2R_LIBRT rt)
endif ()
add_executable ( ${T2R_TARGET} ${T2R_SOURCES})
target_link_libraries( ${T2R_TARGET} yaLIBCFG::yalibcfg StarLet::starlet pthread ${T2R_LIBRT})

#   V.01-06: the MQTT channel (src/t2r_mqtt.c) by libmosquitto - AUTO: when it is found (mosquitto.h + libmosquitto),
#   ON: required, OFF: not built in (an <mqtt> group of the settings is then ignored with MQTTOFF)
set (T2R_MQTT "AUTO" CACHE STRING "The MQTT channel by libmosquitto: AUTO, ON, OFF")
if (NOT T2R_MQTT STREQUAL "OFF")
	find_path (MOSQUITTO_INCLUDE_DIR mosquitto.h)
	find_library (MOSQUITTO_LIBRARY mosquitto)
	if (MOSQUITTO_INCLUDE_DIR AND MOSQUITTO_LIBRARY)
		target_compile_definitions (${T2R_TARGET} PRIVATE T2R_MQTT_MOSQUITTO=1)
		target_include_directories (${T2R_TARGET} PRIVATE ${MOSQUITTO_INCLUDE_DIR})
		target_link_libraries (${T2R_TARGET} ${MOSQUITTO_LIBRARY})
		set (T2R_HAVE_MQTT ON)						# The packages depend on libmosquitto
		message (STATUS "MQTT channel: libmosquitto ${MOSQUITTO_LIBRARY}")
	elseif (T2R_MQTT STREQUAL "ON")
		message (FATAL_ERROR "T2R_MQTT=ON: libmosquitto (mosquitto.h, libmosquitto) is not found")
	else ()
		message (STATUS "MQTT channel: libmosquitto is not found, not built in")
	endif ()
endif ()

#
#   mbus-ctl - the monitoring and control utility: talks to the gateway over its local control socket
#   (see src/t2r_ctl.c, the protocol - src/t2r_ctlproto.h); it shares the message catalogue (src/t2r_msgs.h)
#   with the gateway.
#
set ( T2R_CTL_TARGET    "mbus-ctl" )

add_executable ( ${T2R_CTL_TARGET} src/mbus_ctl.c src/t2r_msgs.h src/t2r_defs.h src/t2r_ctlproto.h)
target_link_libraries( ${T2R_CTL_TARGET} StarLet::starlet pthread)


#------------------------------------------------------------------------------------------------------
#	The tests of the parse of the settings and of the mbus-ctl arguments (CTest, not installed): the old
#	code (sscanf(), strtol() ...) against the $SCAN_FAO one. Each includes its module (t2r_main.c,
#	mbus_ctl.c) with main() renamed, so the static routines are tested as they are. mbus_ctl_str is a regression
#	test of s_str() of mbus-ctl (a text of the buffer size or longer is cut to fit its NUL).
#	They are built, not installed; -DT2R_TESTS=OFF skips them, so does a tree without tests/ (the OpenWrt feed
#	copies none).
#
option (T2R_TESTS "Build the CTest tests of the parse routines and of s_str()" ON)

if (T2R_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/t2r_parse_test.c")
	enable_testing ()

	add_executable (t2r_parse_test tests/t2r_parse_test.c src/t2r_net.c src/t2r_tty.c src/t2r_modbus.c src/t2r_ctl.c src/t2r_mqtt.c src/t2r_host.c)
	target_link_libraries (t2r_parse_test yaLIBCFG::yalibcfg StarLet::starlet pthread ${T2R_LIBRT})
	add_test (NAME t2r_parse COMMAND t2r_parse_test)

	add_executable (mbus_ctl_sel_test tests/mbus_ctl_sel_test.c)
	target_link_libraries (mbus_ctl_sel_test StarLet::starlet pthread)
	add_test (NAME mbus_ctl_sel COMMAND mbus_ctl_sel_test)

	add_executable (mbus_ctl_str_test tests/mbus_ctl_str_test.c)
	target_link_libraries (mbus_ctl_str_test StarLet::starlet pthread)
	add_test (NAME mbus_ctl_str COMMAND mbus_ctl_str_test)
endif ()


#------------------------------------------------------------------------------------------------------
#	Installation:	sbin/mbusgw-t2r, sbin/mbus-ctl
#			etc/mbusgw-t2r/*.conf	- existing configuration files are never overwritten
#			share/doc/mbusgw-t2r/	- documentation, examples and the FTDI udev rule
#
set (T2R_CONFDIR "${CMAKE_INSTALL_FULL_SYSCONFDIR}/mbusgw-t2r")

#	The systemd unit with the paths of this prefix (the binaries, the settings file, the docs)
configure_file (contrib/mbusgw-t2r.service.in ${CMAKE_CURRENT_BINARY_DIR}/mbusgw-t2r.service @ONLY)

install (TARGETS ${T2R_TARGET} ${T2R_CTL_TARGET}
	RUNTIME DESTINATION ${CMAKE_INSTALL_SBINDIR}
)

install (FILES
	README.md
	README_RU.md
	BLOCKNOTE.md
	modbus-t2r.conf
	modbus-t2r_settings.conf
	docs/UserGuide_EN.md
	docs/UserGuide_RU.md
	docs/UserGuide_EN.pdf
	docs/UserGuide_RU.pdf
	LICENSE
	NOTICE
	contrib/99-ftdi-latency.rules
	contrib/98-napi-gmac-txcsum.rules
	${CMAKE_CURRENT_BINARY_DIR}/mbusgw-t2r.service
	DESTINATION ${CMAKE_INSTALL_DOCDIR}
)

install (FILES cmake/deb/copyright DESTINATION ${CMAKE_INSTALL_DOCDIR})

find_program (T2R_GZIP gzip)
if (NOT T2R_GZIP)
	message (FATAL_ERROR "gzip is required to prepare the manual pages and changelog")
endif ()
set (T2R_COMPRESSED_DOCS docs/mbusgw-t2r.8 docs/mbus-ctl.8 cmake/deb/changelog.Debian)
foreach (l_doc IN LISTS T2R_COMPRESSED_DOCS)
	get_filename_component (l_name "${l_doc}" NAME)
	set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${l_doc}")
	execute_process (COMMAND "${T2R_GZIP}" -n -9 -c "${CMAKE_CURRENT_SOURCE_DIR}/${l_doc}"
		OUTPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/${l_name}.gz" RESULT_VARIABLE l_gzip_result)
	if (NOT l_gzip_result STREQUAL "0")
		message (FATAL_ERROR "Failed to compress ${l_doc}: ${l_gzip_result}")
	endif ()
endforeach ()
install (FILES "${CMAKE_CURRENT_BINARY_DIR}/mbusgw-t2r.8.gz" "${CMAKE_CURRENT_BINARY_DIR}/mbus-ctl.8.gz"
	DESTINATION ${CMAKE_INSTALL_MANDIR}/man8)
install (FILES "${CMAKE_CURRENT_BINARY_DIR}/changelog.Debian.gz" DESTINATION ${CMAKE_INSTALL_DOCDIR})

#	The configuration files are put to etc/ only when they are absent: an update must not
#	destroy the has been tuned working configuration.
install (CODE "
	file (MAKE_DIRECTORY \"\$ENV{DESTDIR}${T2R_CONFDIR}\")
	foreach (l_conf modbus-t2r.conf modbus-t2r_settings.conf)
		set (l_dst \"\$ENV{DESTDIR}${T2R_CONFDIR}/\${l_conf}\")
		if (NOT EXISTS \"\${l_dst}\")
			file (INSTALL \"${CMAKE_CURRENT_SOURCE_DIR}/\${l_conf}\"
				DESTINATION \"${T2R_CONFDIR}\")	# file (INSTALL) adds DESTDIR itself
		else ()
			message (STATUS \"Keeping the existing \${l_dst}\")
		endif ()
	endforeach ()
")

#	The systemd unit is installed only when explicitly requested.
option(T2R_SYSTEMD_UNIT "Install the systemd unit (for the .deb and .rpm packages)" OFF)

if (T2R_SYSTEMD_UNIT)
	install (FILES ${CMAKE_CURRENT_BINARY_DIR}/mbusgw-t2r.service DESTINATION /usr/lib/systemd/system)

endif ()

#	The GMAC TX checksum rule of the Rockchip boards (NaPi: the TCP checksum of the card is now and then
#	wrong, see the rule file) goes to the udev directory of the system for the packages: it acts only
#	on an interface of rk_gmac-dwmac. The name is of this package - net2serial may install its own
#	copy next to it. /etc/udev/rules.d/<the same name> -> /dev/null masks it.
option (T2R_UDEV_GMAC_TXCSUM "Install the GMAC TX checksum udev rule (for the .deb and .rpm packages)" ${T2R_SYSTEMD_UNIT})

if (T2R_UDEV_GMAC_TXCSUM)
	install (FILES contrib/98-napi-gmac-txcsum.rules DESTINATION /usr/lib/udev/rules.d
		RENAME 98-mbusgw-t2r-gmac-txcsum.rules)
endif ()

#	'make uninstall' leaves the configuration files in place.
add_custom_target (uninstall
	COMMAND ${CMAKE_COMMAND} -DT2R_CONFDIR=${T2R_CONFDIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/uninstall.cmake
	COMMENT "Uninstalling by install_manifest.txt"
)


add_custom_target(files_config SOURCES
	modbus-t2r.conf
	modbus-t2r_settings.conf

	README.md
	BLOCKNOTE.md
)


#------------------------------------------------------------------------------------------------------
#	The .deb package: 'cpack -G DEB' in the build directory. The configuration files are conffiles -
#	dpkg keeps the has been tuned ones on an upgrade; the unit is installed disabled.
#
configure_file (cmake/deb/conffiles.in ${CMAKE_CURRENT_BINARY_DIR}/deb/conffiles @ONLY)

set (CPACK_GENERATOR			"DEB")
set (CPACK_PACKAGE_NAME			"${PROJECT_NAME}")
set (CPACK_PACKAGE_VENDOR		"StarLet Squad")
set (CPACK_PACKAGE_CONTACT		"Ruslan R. Laishev <zator@yandex.ru>")
set (CPACK_PACKAGE_DESCRIPTION_SUMMARY	"MODBUS TCP to RTU gateway")
set (CPACK_DEBIAN_PACKAGE_DESCRIPTION	"The gateway forwards requests from MODBUS TCP clients to serial RTU devices.
It includes a local monitoring and control utility.")
set (CPACK_PACKAGING_INSTALL_PREFIX	"${CMAKE_INSTALL_PREFIX}")
configure_file (cmake/package-config.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/package-config.cmake @ONLY)
set (CPACK_PROJECT_CONFIG_FILE		"${CMAKE_CURRENT_BINARY_DIR}/package-config.cmake")
set (CPACK_DEBIAN_FILE_NAME		DEB-DEFAULT)		# <name>_<version>-<release>_<arch>.deb
set (CPACK_DEBIAN_PACKAGE_RELEASE	1)
set (CPACK_DEBIAN_PACKAGE_SECTION	"net")
set (CPACK_DEBIAN_PACKAGE_HOMEPAGE	"https://github.com/napilab/mbus-gw-t2r")

#	libc6 (>= ...) by dpkg-shlibdeps; a cross build for an architecture which Debian 12 has no more
#	(mips) has no libc6:<arch> package for dpkg-shlibdeps to look at: -DT2R_DEB_SHLIBDEPS=OFF
#	gives the only dependency - the glibc of the build - explicitly.
option (T2R_DEB_SHLIBDEPS "Dependencies of the .deb by dpkg-shlibdeps" ON)

if (T2R_DEB_SHLIBDEPS)
	set (CPACK_DEBIAN_PACKAGE_SHLIBDEPS	ON)
else ()
	set (CPACK_DEBIAN_PACKAGE_SHLIBDEPS	OFF)
	set (CPACK_DEBIAN_PACKAGE_DEPENDS	"libc6 (>= 2.34)")

	if (T2R_HAVE_MQTT)							# With the scan dpkg-shlibdeps finds it
		string (APPEND CPACK_DEBIAN_PACKAGE_DEPENDS ", libmosquitto1 (>= 2.0)")
	endif ()
endif ()
set (CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
	${CMAKE_CURRENT_BINARY_DIR}/deb/conffiles
	${CMAKE_CURRENT_SOURCE_DIR}/cmake/deb/postinst
	${CMAKE_CURRENT_SOURCE_DIR}/cmake/deb/prerm
	${CMAKE_CURRENT_SOURCE_DIR}/cmake/deb/postrm
)
set (CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)
if (T2R_UDEV_GMAC_TXCSUM)
	set (CPACK_DEBIAN_PACKAGE_RECOMMENDS	"ethtool")		# the GMAC TX checksum rule runs it
endif ()

#	A cross build names the architecture of the package: dpkg of the build host would give its own
set (T2R_DEB_ARCH "" CACHE STRING "The Debian architecture of the .deb of a cross build (armhf, mips, mipsel, mips64el)")

if (T2R_DEB_ARCH)
	set (CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${T2R_DEB_ARCH}")
endif ()

#------------------------------------------------------------------------------------------------------
#	The .rpm package: 'cpack -G RPM' in the build directory (needs rpmbuild). The same file layout as
#	of the .deb; the configuration files are %config(noreplace) - rpm keeps the tuned ones
#	on an upgrade; the unit is installed disabled, the scriptlets are cmake/rpm/{post,preun,postun}.
#
#	The dependency scan of rpmbuild is off: the host of a cross build cannot scan a foreign ELF, so
#	the only run-time requirement - the glibc of the build (2.34, Debian 12) - is given explicitly.
#	yaLIBCFG and StarLet are linked statically - nothing else is needed.
#
set (CPACK_RPM_FILE_NAME		RPM-DEFAULT)		# <name>-<version>-<release>.<arch>.rpm
set (CPACK_RPM_PACKAGE_RELEASE		1)
set (CPACK_RPM_PACKAGE_LICENSE		"Apache-2.0")		# see NOTICE
set (CPACK_RPM_PACKAGE_GROUP		"Applications/Communications")
set (CPACK_RPM_PACKAGE_URL		"https://github.com/napilab/mbus-gw-t2r")
set (CPACK_RPM_PACKAGE_AUTOREQPROV	OFF)
set (CPACK_RPM_PACKAGE_REQUIRES		"glibc >= 2.34")

#	V.01-06: with the MQTT channel libmosquitto is the second run-time requirement - by its soname, which every rpm
#	distribution provides (Fedora: mosquitto; RHEL/Rocky: mosquitto of EPEL)
if (T2R_HAVE_MQTT)
	if (CMAKE_SIZEOF_VOID_P EQUAL 8)
		string (APPEND CPACK_RPM_PACKAGE_REQUIRES ", libmosquitto.so.1()(64bit)")
	else ()
		string (APPEND CPACK_RPM_PACKAGE_REQUIRES ", libmosquitto.so.1")
	endif ()
endif ()
set (CPACK_RPM_POST_INSTALL_SCRIPT_FILE		${CMAKE_CURRENT_SOURCE_DIR}/cmake/rpm/post)
set (CPACK_RPM_PRE_UNINSTALL_SCRIPT_FILE	${CMAKE_CURRENT_SOURCE_DIR}/cmake/rpm/preun)
set (CPACK_RPM_POST_UNINSTALL_SCRIPT_FILE	${CMAKE_CURRENT_SOURCE_DIR}/cmake/rpm/postun)
set (CPACK_PACKAGE_RELOCATABLE		OFF)			# the unit is in /usr/lib/...: not relocatable
set (CPACK_RPM_PACKAGE_DESCRIPTION	"A yet another gateway for MODBUS (TCP to RTU): the TCP clients to the RS-485/RS-232 serial lines.
The unit mbusgw-t2r.service is installed disabled: tune the settings file, then 'systemctl enable --now mbusgw-t2r'.")
set (CPACK_RPM_USER_FILELIST
	"%config(noreplace) ${T2R_CONFDIR}/modbus-t2r.conf"
	"%config(noreplace) ${T2R_CONFDIR}/modbus-t2r_settings.conf"
)

#	CPack marks the files installed to an absolute path (the unit) as %config, and owns the
#	directories of systemd: the unit is an ordinary file, the directories belong to systemd.
if (T2R_SYSTEMD_UNIT)
	list (APPEND CPACK_RPM_USER_FILELIST "%attr(0644,root,root) /usr/lib/systemd/system/mbusgw-t2r.service")
endif ()
if (T2R_UDEV_GMAC_TXCSUM)
	list (APPEND CPACK_RPM_USER_FILELIST "%attr(0644,root,root) /usr/lib/udev/rules.d/98-mbusgw-t2r-gmac-txcsum.rules")
	set (CPACK_RPM_PACKAGE_SUGGESTS	"ethtool")		# the GMAC TX checksum rule runs it
endif ()
set (CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION "/usr/lib/systemd;/usr/lib/systemd/system;/usr/lib/udev;/usr/lib/udev/rules.d;/usr/sbin;/usr/share/man;/usr/share/man/man8")

#	A cross build names the architecture of the package (x86_64, armv7hl, aarch64, mips, mipsel,
#	mips64el) - CPack takes the one of the build host otherwise. The binary is of a foreign
#	architecture: rpmbuild must neither strip it by the strip of the host nor make a debuginfo.
set (T2R_RPM_ARCH "" CACHE STRING "The rpm architecture of the .rpm of a cross build (armv7hl, mips, mipsel, mips64el)")

set (CPACK_RPM_SPEC_MORE_DEFINE "%define _build_id_links none")		# no /usr/lib/.build-id/ links

if (T2R_RPM_ARCH)
	set (CPACK_RPM_PACKAGE_ARCHITECTURE "${T2R_RPM_ARCH}")
	set (CPACK_RPM_SPEC_MORE_DEFINE "%define _build_id_links none
%define __os_install_post %{nil}
%define debug_package %{nil}")
endif ()

include (CPack)
