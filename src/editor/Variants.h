// Objects that act differently depending on the column they are placed in.
// Their scripts read spawn_x % 2 (most of them), or the column mod 3 or 4, when
// they start; the editor shows which variant a cell gives.
#pragma once

#include <string_view>

namespace smf2::editor {

struct Variant {
    // A short mark drawn on the cell when the variants look alike ("" for
    // none: the picture already differs, see GlRenderer's kEditorPictures).
    std::string_view mark;
    // A Box_object Type drawn as the mark instead (0 for none): the feather
    // of a caped Super Koopa.
    int itemMark;
    // What the object does in this variant, for the status bar.
    std::string_view what;
};

// The variant object g has at column `column`, or nullptr if g acts the
// same in every column.
const Variant* columnVariant(int g, int column);

} // namespace smf2::editor
