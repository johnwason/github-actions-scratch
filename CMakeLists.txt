cmake_minimum_required(VERSION 3.16)
project(RobotRaconteurOctave CXX)

# Native GNU Octave (.oct) binding for Robot Raconteur.
# RobotRaconteurCore is built separately (scripts/build_rr.sh) from the upstream source tree.

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(RR_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../robotraconteur" CACHE PATH "Robot Raconteur source tree")
set(RR_BUILD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/rr-build" CACHE PATH "Robot Raconteur build tree")

find_library(
    RR_CORE_LIB
    NAMES RobotRaconteurCore
    PATHS "${RR_BUILD_DIR}/out/lib" "${RR_BUILD_DIR}/out_debug/lib" "${RR_BUILD_DIR}/out_reldebug/lib"
    NO_DEFAULT_PATH REQUIRED)

find_package(Boost COMPONENTS date_time filesystem system regex chrono atomic thread random program_options locale
             REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

find_program(MKOCTFILE mkoctfile REQUIRED)
execute_process(COMMAND ${MKOCTFILE} -p OCTINCLUDEDIR OUTPUT_VARIABLE OCT_INCLUDE_DIR OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND ${MKOCTFILE} -p OCTLIBDIR OUTPUT_VARIABLE OCT_LIB_DIR OUTPUT_STRIP_TRAILING_WHITESPACE)
get_filename_component(OCT_INCLUDE_PARENT "${OCT_INCLUDE_DIR}" DIRECTORY)
find_library(OCTINTERP_LIB octinterp PATHS "${OCT_LIB_DIR}" NO_DEFAULT_PATH REQUIRED)
find_library(OCTAVE_LIB octave PATHS "${OCT_LIB_DIR}" NO_DEFAULT_PATH REQUIRED)

add_library(
    RobotRaconteurOct MODULE
    src/rr_octave.cc
    src/rr_octave_util.cc
    src/rr_octave_convert.cc
    src/rr_octave_stub.cc
    src/rr_octave_pipe_wire.cc
    src/rr_octave_memory.cc
    src/rr_octave_node.cc
    src/rr_octave_server.cc
    src/rr_octave_subscription.cc
    src/rr_octave_generator.cc)

target_include_directories(RobotRaconteurOct PRIVATE src "${RR_SOURCE_DIR}/RobotRaconteurCore/include"
                                                     "${OCT_INCLUDE_PARENT}" "${OCT_INCLUDE_DIR}")
target_compile_definitions(RobotRaconteurOct PRIVATE ROBOTRACONTEUR_USE_OPENSSL BOOST_ALL_DYN_LINK)
target_link_libraries(
    RobotRaconteurOct
    PRIVATE ${RR_CORE_LIB}
            Boost::date_time
            Boost::filesystem
            Boost::system
            Boost::regex
            Boost::chrono
            Boost::atomic
            Boost::thread
            Boost::random
            Boost::program_options
            Boost::locale
            OpenSSL::SSL
            OpenSSL::Crypto
            Threads::Threads
            ${CMAKE_DL_LIBS}
            ${OCTINTERP_LIB}
            ${OCTAVE_LIB})
set_target_properties(RobotRaconteurOct PROPERTIES PREFIX "" SUFFIX ".oct" LIBRARY_OUTPUT_DIRECTORY
                                                                           "${CMAKE_BINARY_DIR}/out/Octave")
option(RR_OCT_ASAN "Build the Octave module with AddressSanitizer (run octave with LD_PRELOAD=libasan.so)" OFF)
if(RR_OCT_ASAN)
    target_compile_options(RobotRaconteurOct PRIVATE -fsanitize=address -fno-omit-frame-pointer)
    target_link_options(RobotRaconteurOct PRIVATE -fsanitize=address)
endif()

if(CMAKE_COMPILER_IS_GNUCXX AND NOT RR_OCT_ASAN)
    # Keep static RR/boost symbols private to the module
    target_link_options(RobotRaconteurOct PRIVATE -Wl,--exclude-libs,ALL -Wl,--no-undefined)
endif()

# Copy the Octave .m API next to the .oct file (always, so .m edits are picked up)
add_custom_target(
    RobotRaconteurOct_m ALL
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/m" "${CMAKE_BINARY_DIR}/out/Octave"
    DEPENDS RobotRaconteurOct)
