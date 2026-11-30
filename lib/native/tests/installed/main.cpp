#include <diptrace/io.hpp>

#ifdef CHECK_FONTS
#include <diptrace/font_service.hpp>
#endif

int main() {
    using namespace diptrace;
    auto design = schematic::new_schematic(u"Consumer");
    const auto root = design.root().child("Schematic");
    const auto sheet = root.child("Pages").child("Page");
    auto parts = root.child("Components");
    auto part = parts.add("Part", schematic::new_part(sheet, u"Resistor", u"R1"));
    part.set("Value", u"1k");
    const auto reopened = read(write(design, Format::dchxml));
    const auto saved = reopened.root().child("Schematic").child("Components").child("Part");
    if (saved.text("RefDes") != u"R1" || saved.text("Value") != u"1k") return 1;
#ifdef CHECK_FONTS
    const text::FontService fonts({});
    if (fonts.cache_usage().faces != 0) return 2;
#endif
}
