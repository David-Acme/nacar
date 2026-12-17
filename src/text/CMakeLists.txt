nacar_module(NAME text SOURCES font-face.cc shape-run.cc rasterize-glyph.cc glyph-cache.cc DEPENDS nacar::base-error nacar::base-text nacar::render-atlas nacar::text-fonts harfbuzz::harfbuzz Freetype::Freetype)
add_subdirectory(fonts)
add_subdirectory(paragraph)
