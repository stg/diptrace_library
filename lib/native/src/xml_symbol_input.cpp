#include "xml_symbol_input.hpp"

namespace diptrace::detail::xml_symbol {
namespace {
#include "generated/library_xml_dialects.inc"
}

const XMLVocabulary vocabulary{{component_number_attributes, component_number_attributes_scoped},
    {component_boolean_attributes, component_boolean_attributes_scoped},
    {component_number_text, component_number_text_scoped}, {component_boolean_text, component_boolean_text_scoped}};

} // namespace diptrace::detail::xml_symbol
