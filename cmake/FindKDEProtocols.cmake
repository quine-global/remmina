# Toggle KDE Output Device v2 support (default: ON)
option(ENABLE_KDE_OUTPUT_ORDER_V1 "Enable kde_output_order_v1 protocol support" ON)

if(ENABLE_KDE_OUTPUT_ORDER_V1)
    find_file(KDE_OUTPUT_ORDER_V1_XML
        NAMES "kde-output-order-v1.xml"
        PATHS "$ENV{XDG_DATA_DIRS}/plasma-wayland-protocols"
              "/usr/share/plasma-wayland-protocols"
              "/usr/local/share/plasma-wayland-protocols"
        NO_DEFAULT_PATH)

    if(KDE_OUTPUT_ORDER_V1_XML)
        message(STATUS "[OK] KDE Output Device v2 protocol found: ${KDE_OUTPUT_ORDER_V1_XML}")
        set(KDE_OUTPUT_ORDER_V1_XML_H "${CMAKE_BINARY_DIR}/generated/kde-output-order-v1-client.h")
        set(KDE_OUTPUT_ORDER_V1_XML_C "${CMAKE_BINARY_DIR}/generated/kde-output-order-v1-client.c")

        # wayland-scanner does not create its output directory, and this module is
        # included long before anything else populates the build tree, so on a clean
        # build directory the generation would fail.
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/generated")

        # Two COMMANDs in one execute_process() form a pipeline and only report the
        # last command's exit status, so run and check them separately.
        execute_process(
            COMMAND wayland-scanner client-header "${KDE_OUTPUT_ORDER_V1_XML}" "${KDE_OUTPUT_ORDER_V1_XML_H}"
            RESULT_VARIABLE SCANNER_HEADER_RESULT)
        execute_process(
            COMMAND wayland-scanner public-code "${KDE_OUTPUT_ORDER_V1_XML}" "${KDE_OUTPUT_ORDER_V1_XML_C}"
            RESULT_VARIABLE SCANNER_CODE_RESULT)

        if(SCANNER_HEADER_RESULT EQUAL 0 AND SCANNER_CODE_RESULT EQUAL 0)
            set(HAVE_KDE_OUTPUT_ORDER_V1 1)
        else()
            message(STATUS "[SKIP] wayland-scanner failed, kde_output_order_v1 support disabled")
            set(KDE_OUTPUT_ORDER_V1_XML_C "")
            set(HAVE_KDE_OUTPUT_ORDER_V1 0)
        endif()
    else()
        message(STATUS "[SKIP] kde_output_order_v1 not found. Will fallback gracefully at runtime.")
        set(KDE_OUTPUT_ORDER_V1_XML_C "")
        set(HAVE_KDE_OUTPUT_ORDER_V1 0)
    endif()

endif()
set(KDE_OUTPKODE_GENERATED_C "${KDE_OUTPUT_ORDER_V1_XML_C}")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/config.h.in" "${CMAKE_BINARY_DIR}/config.h" @ONLY)
