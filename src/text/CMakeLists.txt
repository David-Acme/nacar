nacar_module(NAME text SOURCES font-face.cc shape-run.cc rasterize-glyph.cc glyph-cache.cc DEPENDS nacar::base-error nacar::base-text nacar::render-atlas harfbuzz::harfbuzz Freetype::Freetype)
add_subdirectory(paragraph)
