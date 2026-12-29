# librashader is written in Rust, and so this port needs cargo, which GitHub's Windows
# machines have. The terminal loads the DLL only once somebody uses a RetroArch preset.
set(VCPKG_POLICY_DLLS_IN_STATIC_LIBRARY enabled)
set(VCPKG_POLICY_DLLS_WITHOUT_LIBS enabled)
set(VCPKG_POLICY_MISMATCHED_NUMBER_OF_BINARIES enabled)
set(VCPKG_BUILD_TYPE release)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO SnowflakePowered/librashader
    REF "librashader-v${VERSION}"
    SHA512 844f4afe90580aefcf8ef980627e40d80edd72881000e642b3c42923fc2b88745701fb0802c085ec8b280cbc23b4ad7268e61635a33c02d2ba492f55f4d77a97
    HEAD_REF master
)

# vcpkg clears PATH, so cargo has to be looked for.
find_program(CARGO cargo PATHS "$ENV{CARGO_HOME}/bin" "$ENV{USERPROFILE}/.cargo/bin" REQUIRED)
get_filename_component(CARGO_BIN "${CARGO}" DIRECTORY)

if(VCPKG_TARGET_ARCHITECTURE STREQUAL "arm64")
    set(RUST_TARGET aarch64-pc-windows-msvc)
    vcpkg_execute_required_process(
        COMMAND "${CARGO_BIN}/rustup" target add ${RUST_TARGET}
        WORKING_DIRECTORY "${SOURCE_PATH}"
        LOGNAME rustup-${TARGET_TRIPLET}
    )
else()
    set(RUST_TARGET x86_64-pc-windows-msvc)
endif()

# The same static C runtime as the terminal, so that the DLL needs nothing else.
set(ENV{RUSTFLAGS} "-C target-feature=+crt-static")
set(TARGET_DIR "${CURRENT_BUILDTREES_DIR}/${TARGET_TRIPLET}-rel")

vcpkg_execute_required_process(
    COMMAND "${CARGO}" rustc
        --package librashader-capi
        --profile optimized
        --crate-type cdylib
        --no-default-features
        --features runtime-d3d11
        --locked
        --target ${RUST_TARGET}
        --target-dir "${TARGET_DIR}"
    WORKING_DIRECTORY "${SOURCE_PATH}"
    LOGNAME cargo-${TARGET_TRIPLET}
)

file(INSTALL "${TARGET_DIR}/${RUST_TARGET}/optimized/librashader_capi.dll" DESTINATION "${CURRENT_PACKAGES_DIR}/bin" RENAME librashader.dll)
file(INSTALL "${SOURCE_PATH}/include/librashader.h" DESTINATION "${CURRENT_PACKAGES_DIR}/include")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE.md")
