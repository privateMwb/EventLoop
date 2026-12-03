# NOTE: the REF/SHA512 values below are placeholders until the first tag:
# `.github/workflows/update.yml` runs scripts/update_package_files.py on every
# v* tag and rewrites them with the tagged commit and the commit each
# libs/internal submodule points at. SHA512 0 is vcpkg's standard way to get
# the real hash by hand: run the install once, it fails with the actual SHA512
# for each download, and you paste that in.
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO privateMwb/EventLoop
    REF 0000000000000000000000000000000000000000
    SHA512 0
)

# GitHub archive tarballs never include submodule content, so EventLoop's
# internal libraries under libs/internal/ are fetched separately here,
# each pinned to the exact commit the submodule points at, then copied
# into place.
vcpkg_from_github(
    OUT_SOURCE_PATH THREADPOOLPRO_SOURCE_PATH
    REPO privateMwb/ThreadPoolPro
    REF 74dab09d3d4cf3ab4ff7bdd97a5f43910172289e
    SHA512 0
)
vcpkg_from_github(
    OUT_SOURCE_PATH FUNCTIONPRO_SOURCE_PATH
    REPO privateMwb/FunctionPro
    REF 15325707977a243088616f49ffbb7793c8413151
    SHA512 0
)
vcpkg_from_github(
    OUT_SOURCE_PATH POOLALLOCATOR_SOURCE_PATH
    REPO privateMwb/PoolAllocator
    REF ed2bd61f105d2a089bb0317fd7ed1be543d7ceb8
    SHA512 0
)

foreach(SUBMODULE_NAME ThreadPoolPro FunctionPro PoolAllocator)
    file(REMOVE_RECURSE "${SOURCE_PATH}/libs/internal/${SUBMODULE_NAME}")
endforeach()
file(RENAME "${THREADPOOLPRO_SOURCE_PATH}" "${SOURCE_PATH}/libs/internal/ThreadPoolPro")
file(RENAME "${FUNCTIONPRO_SOURCE_PATH}" "${SOURCE_PATH}/libs/internal/FunctionPro")
file(RENAME "${POOLALLOCATOR_SOURCE_PATH}" "${SOURCE_PATH}/libs/internal/PoolAllocator")

set(VCPKG_PORT_NAME EventLoop)

# Consumers only need the library itself, not the tests, benchmarks,
# regression tools, or examples.
vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DBUILD_TESTS=OFF
        -DBUILD_BENCHMARKS=OFF
        -DBUILD_REGRESSION=OFF
        -DBUILD_EXAMPLES=OFF
)

vcpkg_cmake_install()

vcpkg_cmake_config_fixup(
    PACKAGE_NAME ${VCPKG_PORT_NAME}
    CONFIG_PATH lib/cmake/${VCPKG_PORT_NAME}
)

# This library is compiled (not header-only), so debug binaries are
# real and must be kept — only the duplicate debug/include headers
# are removed.
file(
    REMOVE_RECURSE
    "${CURRENT_PACKAGES_DIR}/debug/include"
)

vcpkg_install_copyright(
    FILE_LIST "${SOURCE_PATH}/LICENSE"
)
