cmake_minimum_required(VERSION 3.18)
project(ShadowIRCd VERSION 4.0.1 LANGUAGES C)

if(WIN32 AND NOT MINGW)
  message(FATAL_ERROR "Use MinGW-w64 GCC with Ninja on Windows.")
elseif(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "This build supports Linux and Windows (MinGW-w64).")
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/include/setup.h")
  message(FATAL_ERROR "A legacy configure header exists. Move include/setup.h aside before building with CMake.")
endif()
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR "Use an out-of-source build, e.g. cmake -S . -B build.")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(cmake/setup.h.in "${generated}/setup.h" @ONLY)

# Retain the original INFO credits without depending on a Unix shell.
file(STRINGS Shadow-team credits REGEX "^[^$]")
string(REPLACE "\"" "" credits "${credits}")
string(REPLACE ";" "\",\n    \"" credits "${credits}")
string(TIMESTAMP build_date "%Y-%m-%d" UTC)
configure_file(cmake/version.c.in "${generated}/version.c" @ONLY)

add_executable(ircd
  src/balloc.c src/channel.c src/channel_mode.c src/client.c src/client_silence.c
  src/cluster.c src/csvlib.c src/dbuf.c src/event.c src/fdlist.c src/fileio.c
  src/getopt.c src/hash.c src/hook.c src/hostmask.c src/irc_getaddrinfo.c
  src/irc_getnameinfo.c src/irc_res.c src/irc_reslib.c src/irc_string.c
  src/ircd.c src/ircd_signal.c src/isupport.c src/list.c src/listener.c src/m_error.c
  src/match.c src/md5.c src/memory.c src/motd.c src/newconf.c src/numeric.c
  src/packet.c src/parse.c src/patricia.c src/reject.c src/restart.c src/resv.c
  src/s_auth.c src/s_bsd.c src/s_conf.c src/s_debug.c src/s_log.c src/s_misc.c
  src/s_serv.c src/s_stats.c src/s_user.c src/send.c src/simban.c
  src/sprintf_irc.c src/tools.c src/umodes.c src/whowas.c
  src/irc_regex.c src/oper_hash.c src/tls.c src/anope.c
  parser/lex.yy.c parser/y.tab.c
  "${generated}/version.c" "${generated}/modules.c")
target_include_directories(ircd PRIVATE "${generated}" include parser)
find_path(PCRE2_INCLUDE_DIR pcre2.h REQUIRED)
find_library(PCRE2_LIBRARY NAMES pcre2-8 REQUIRED)
find_path(SODIUM_INCLUDE_DIR sodium.h REQUIRED)
find_library(SODIUM_LIBRARY NAMES sodium libsodium REQUIRED)
find_package(OpenSSL 3.0 REQUIRED COMPONENTS SSL Crypto)
add_executable(operhash tools/operhash.c src/oper_hash.c)
foreach(target IN ITEMS ircd operhash)
  target_include_directories(${target} PRIVATE include "${SODIUM_INCLUDE_DIR}")
  target_link_libraries(${target} PRIVATE "${SODIUM_LIBRARY}")
  if(WIN32)
    target_compile_definitions(${target} PRIVATE SODIUM_STATIC)
    target_link_libraries(${target} PRIVATE bcrypt advapi32)
    target_link_options(${target} PRIVATE -static)
  endif()
endforeach()
target_include_directories(ircd PRIVATE "${PCRE2_INCLUDE_DIR}")
target_link_libraries(ircd PRIVATE "${PCRE2_LIBRARY}" OpenSSL::SSL OpenSSL::Crypto)
target_compile_options(ircd PRIVATE $<$<COMPILE_LANGUAGE:C>:-fno-strict-aliasing>)

if(WIN32)
  enable_language(RC)
  target_sources(ircd PRIVATE src/crypt.c src/inet_misc.c src/s_bsd_windows.c assets/ircd.rc)
  set_source_files_properties(assets/ircd.rc PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/shadowircd.ico")
  target_compile_definitions(ircd PRIVATE _WIN32_WINNT=0x0601 WIN32_LEAN_AND_MEAN NOMINMAX)
  target_compile_definitions(ircd PRIVATE PCRE2_STATIC)
  target_link_libraries(ircd PRIVATE ws2_32 iphlpapi psapi crypt32 user32 gdi32 advapi32 bcrypt)
else()
  target_sources(ircd PRIVATE src/s_bsd_poll.c)
  target_compile_definitions(ircd PRIVATE _GNU_SOURCE)
  target_link_libraries(ircd PRIVATE crypt)
endif()

# Link each standard module with a unique name, retaining its actual init
# routine (commands, hooks and configuration). No runtime loader is needed.
function(register_modules group)
  foreach(name IN LISTS ARGN)
    string(MAKE_C_IDENTIFIER "${group}_${name}" id)
    set(source "modules/${group}/${name}.c")
    target_sources(ircd PRIVATE "${source}")
    set_property(SOURCE "${source}" PROPERTY COMPILE_DEFINITIONS
      SHADOW_MODULE _modinit=init_${id} _moddeinit=deinit_${id}
      _version=version_${id} _desc=desc_${id})
    string(APPEND declarations "extern void init_${id}(void);\n")
    string(APPEND initializers "    init_${id}();\n")
  endforeach()
  set(declarations "${declarations}" PARENT_SCOPE)
  set(initializers "${initializers}" PARENT_SCOPE)
endfunction()

register_modules(core die join kick kill message mode nick part quit server sjoin squit)
register_modules(commands
  accept admin away clearchan close connect dccallow dmem etrace help info invite
  ison jupe killhost kline knock links list locops ltrace lusers map mkpasswd
  monitor motd names ojoin omotd oper operspy operwall pass ping pong rehash
  restart resv sendraw set setcloak setident setname shun silence stats testline
  time topic trace unrestrict user userhost users version wallops who whois whowas xline)
register_modules(protocol
  encap eob svinfo svscloak svsident svskill svsjoin svsname svsnick svspart tburst tssync)
register_modules(other auth-dns auth-identd cloak spy_notices)
configure_file(cmake/modules.c.in "${generated}/modules.c" @ONLY)

install(TARGETS ircd operhash RUNTIME DESTINATION bin)
install(FILES LICENSE DESTINATION .)
if(WIN32)
  install(PROGRAMS cmake/Iniciar.cmd DESTINATION .)
  install(FILES cmake/Start-ShadowServices.ps1 DESTINATION bin)
endif()

# Prepare a runnable build tree and initialize a new install once.
configure_file(cmake/runtime.cmake.in "${generated}/runtime.cmake" @ONLY)
set(runtime_root "${CMAKE_BINARY_DIR}")
include("${generated}/runtime.cmake")
unset(runtime_root)
install(SCRIPT "${generated}/runtime.cmake")

include(CTest)
set(SHADOW_ANOPE_ROOT "" CACHE PATH "Optional Anope 2.0.21 installation for integration tests")
if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
  find_package(Python3 3.8 COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME irc-local COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.py" "$<TARGET_FILE:ircd>")
    find_program(OPENSSL_CLI openssl)
    if(SHADOW_ANOPE_ROOT)
      add_test(NAME irc-anope COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/anope.py" "$<TARGET_FILE:ircd>" "${SHADOW_ANOPE_ROOT}")
      set_tests_properties(irc-anope PROPERTIES TIMEOUT 120)
      if(OPENSSL_CLI AND EXISTS "${SHADOW_ANOPE_ROOT}/lib/modules/m_ssl_openssl.so")
        add_test(NAME irc-anope-tls COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/anope.py" "$<TARGET_FILE:ircd>"
          "${SHADOW_ANOPE_ROOT}" "${OPENSSL_CLI}")
        set_tests_properties(irc-anope-tls PROPERTIES TIMEOUT 120)
      endif()
    endif()
    if(OPENSSL_CLI)
      add_test(NAME irc-security COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/security.py" "$<TARGET_FILE:ircd>" "${OPENSSL_CLI}")
      set_tests_properties(irc-security PROPERTIES TIMEOUT 100)
    else()
      message(WARNING "Install the openssl CLI for the irc-security test.")
    endif()
    set_tests_properties(irc-local PROPERTIES TIMEOUT 90)
  endif()
endif()
