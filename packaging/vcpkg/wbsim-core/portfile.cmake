# DRAFT vcpkg port. Before submitting to microsoft/vcpkg: publish the v0.2.0 tag, then replace SHA512 with the
# value vcpkg prints on the first failed download (`vcpkg install wbsim-core --overlay-ports=packaging/vcpkg`).
set(VCPKG_BUILD_TYPE release) # header-only

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO Helyosfer/wbsim-core
    REF "v${VERSION}"
    SHA512 0
    HEAD_REF main
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        -DWBSIM_BUILD_TESTS=OFF
        -DWBSIM_BUILD_EXAMPLES=OFF
        -DWBSIM_BUILD_BENCH=OFF
        -DWBSIM_BUILD_C_API=OFF
)
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME wbsim_core CONFIG_PATH lib/cmake/wbsim_core)
vcpkg_fixup_pkgconfig()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/lib")
file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
