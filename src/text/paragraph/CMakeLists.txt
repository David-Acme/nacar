nacar_module(NAME text-paragraph SOURCES paragraph-allocator.cc paragraph-analyze.cc paragraph-bidi.cc paragraph-break.cc paragraph-layout.cc paragraph-place.cc paragraph-query.cc DEPENDS nacar::text nacar::base-text nacar::base-error SheenBidi::SheenBidi libunibreak::libunibreak)
set_target_properties(nacar_text_paragraph PROPERTIES POSITION_INDEPENDENT_CODE ON)
