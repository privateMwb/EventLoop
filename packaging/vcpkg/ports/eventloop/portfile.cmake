# NOTE: the REF/SHA512 values below are placeholders until the first tag:
# `.github/workflows/update.yml` runs scripts/update_package_files.py on every
# v* tag and rewrites them with the tagged commit and the commit each
# libs/internal submodule points at. SHA512 0 is vcpkg's standard way to get
# the real hash by hand: run the install once, it fails with the actual SHA512
# for each download, and you paste that in.
vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO privateMwb/EventLoop
    REF cdabd9d6ef8d36ac68f4ab84effaaa0f7dfa2d97
    SHA512 a9e16db5b8e87afd42675ecdc2388117a55390856eec18c5621c70f8fcf7bdaa9a103ab8b6dd1a782597043cb451ae594337b348a8056ae4196ef07a7605f11e
)

# GitHub archive tarballs never include submodule content, so EventLoop's
# internal libraries under libs/internal/ are fetched separately here,
# each pinned to the exact commit the submodule points at, then copied
# into place.
vcpkg_from_github(
    OUT_SOURCE_PATH THREADPOOLPRO_SOURCE_PATH
    REPO privateMwb/ThreadPoolPro
    REF 74dab09d3d4cf3ab4ff7bdd97a5f43910172289e
    SHA512 36e498976bbfe6cba26474f7baae4361d7349165cddfa882d16f6365858a9c4ab59659d3975757791affb823419bbe2d58cb6b0f90d249c5722e10a0c4f68296
)
vcpkg_from_github(
    OUT_SOURCE_PATH FUNCTIONPRO_SOURCE_PATH
    REPO privateMwb/FunctionPro
    REF 15325707977a243088616f49ffbb7793c8413151
    SHA512 7cf261bfe5ff8e95c393ca265d5e97f863b2654fe6a71a5bb1d59fc67c31cc634df201a4f8898bcc9aad28e3d6c5d552e6dc2ff970831e29d994b81b42e96d5d
)
vcpkg_from_github(
    OUT_SOURCE_PATH POOLALLOCATOR_SOURCE_PATH
    REPO privateMwb/PoolAllocator
    REF ed2bd61f105d2a089bb0317fd7ed1be543d7ceb8
    SHA512 d9e07f287e5d8e3e5fd3b2b649b6f6b81a9c7793518032d5aecaa27d9bb64029fe6d5ebf78619b77757a8602a07fdf4d16a5a4141f316cd30a39b8bcd47d18ed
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
