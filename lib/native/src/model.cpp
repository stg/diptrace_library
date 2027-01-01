#include <diptrace/model.hpp>
#include <diptrace/detail/record_pool.hpp>
#include <diptrace/detail/assembly.hpp>
#include <diptrace/detail/comparison_projection.hpp>
#include <diptrace/query.hpp>
#include <diptrace/validation.hpp>

#include "model_leaf_detach.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace diptrace {
namespace {
constexpr auto none = std::numeric_limits<std::uint32_t>::max();
constexpr auto no_kind = std::numeric_limits<std::uint16_t>::max();

bool forwards_property(Calculation calculation) {
    return calculation == Calculation::ancestor_property || calculation == Calculation::related_property;
}

template<class T> void capacity(std::vector<T>& values, std::size_t wanted) {
    if (wanted <= values.capacity()) return;
    if (wanted > values.max_size()) throw std::length_error("model storage too large");
    const auto growth = values.capacity() / 2 + 1;
    values.reserve(std::max(wanted, values.capacity() > values.max_size() - growth
        ? values.max_size() : values.capacity() + growth));
}
struct Names {
    using is_transparent = void;
    std::size_t operator()(std::string_view text) const noexcept { return std::hash<std::string_view>{}(text); }
};
using NameMap = std::unordered_map<std::string, std::uint16_t, Names, std::equal_to<>>;
struct Owned {
    std::uint16_t name;
    std::vector<std::uint16_t> types;
    std::uint32_t minimum;
    std::optional<std::uint32_t> maximum;
};
struct Definition {
    std::shared_ptr<const detail::RecordLayout> fields;
    std::vector<Owned> children;
    struct Link {
        std::string name;
        detail::Field field;
        std::vector<std::uint16_t> types;
        std::uint16_t scope;
        bool required;
        std::optional<SelectionScope> selection = {};
        ReferenceValidation validate = nullptr;
        std::optional<IndexedChoice> indexed = {};
    };
    std::vector<Link> references;
    NameMap reference_names;
    std::vector<ComputedField> computed;
    NameMap computed_names;
    bool has_selections = false;
    std::vector<std::string> guarded_properties = {};
    RecordValidation validate = nullptr;
    std::vector<std::string> reference_inputs = {};
    struct PrefixLimit { std::uint16_t collection; std::string field; };
    std::vector<PrefixLimit> prefix_limits = {};
    bool has_prefix_choices = false;
    std::vector<ProjectedField> projections = {};
    ProjectionDependents projection_dependents = nullptr;
    bool can_be_target = false;
    bool has_ordinal_values = false;
};
}
namespace detail {
struct RecordEdit {
    std::uint32_t slot;
    std::vector<NamedValue> values;
};
struct EditPreview {
    std::uint32_t edited = none;
    std::span<const NamedValue> values = {};
    std::uint32_t moving = none, parent = none;
    std::uint16_t kind = no_kind;
    std::string_view removed = {};
    std::optional<std::size_t> ordinal = {};
    bool deleting = false;
    std::span<const RecordEdit> related = {};
};
}
namespace { using Preview = detail::EditPreview; }

struct Schema::Impl {
    std::vector<Definition> records;
    std::vector<std::string> names;
    NameMap type_ids, name_ids;
    bool has_indexed_choices = false;
    bool has_projections = false;

    std::uint16_t intern(std::string_view name) {
        if (const auto found = name_ids.find(name); found != name_ids.end()) return found->second;
        if (names.size() >= no_kind) throw std::length_error("too many schema names");
        const auto id = static_cast<std::uint16_t>(names.size());
        names.emplace_back(name);
        name_ids.emplace(names.back(), id);
        return id;
    }
    std::uint16_t type(std::string_view name) const {
        const auto found = type_ids.find(name);
        if (found == type_ids.end()) throw std::invalid_argument("unknown record type: " + std::string(name));
        return found->second;
    }
    std::uint16_t name(std::string_view name) const noexcept {
        const auto found = name_ids.find(name);
        return found == name_ids.end() ? no_kind : found->second;
    }
    const Owned& child(std::uint16_t type, std::uint16_t kind) const {
        const auto& children = records[type].children;
        const auto found = std::find_if(children.begin(), children.end(), [kind](const Owned& item) { return item.name == kind; });
        if (found == children.end()) throw std::invalid_argument("undeclared child kind");
        return *found;
    }
};

Schema::Schema(std::vector<RecordDefinition> records) : impl_(std::make_unique<Impl>()) {
    if (records.empty() || records.size() >= no_kind) throw std::invalid_argument("schema needs a bounded nonempty record catalogue");
    impl_->intern("");
    for (const auto& record : records) {
        if (record.name.empty()) throw std::invalid_argument("record type needs a name");
        const auto index = static_cast<std::uint16_t>(impl_->records.size());
        if (!impl_->type_ids.emplace(record.name, index).second) throw std::invalid_argument("duplicate record type");
        impl_->intern(record.name);
        auto fields = record.fields;
        bool has_ordinal_values = false;
        for (const auto& field : fields) {
            if (field.kind == FieldKind::reference || field.kind == FieldKind::integer_or_reference)
                throw std::invalid_argument("declare relationships using ReferenceDefinition");
            if (field.ordinal_on_null) {
                if (field.kind != FieldKind::integer || !field.required || !field.nullable || !field.choices.empty())
                    throw std::invalid_argument("an ordinal-backed field requires a required nullable integer without choices");
                has_ordinal_values = true;
            }
        }
        for (const auto& reference : record.references) {
            if (reference.indexed)
                fields.push_back({reference.name, FieldKind::integer_or_reference, !reference.indexed->optional});
            else fields.push_back({reference.name, FieldKind::reference, true, !reference.required});
        }
        impl_->records.push_back({std::make_shared<detail::RecordLayout>(record.name, std::move(fields)), {}, {}, {}, {}, {}});
        impl_->records.back().has_ordinal_values = has_ordinal_values;
    }
    for (std::size_t i = 0; i != records.size(); ++i) {
        std::vector<std::uint16_t> seen;
        for (const auto& child : records[i].children) {
            if (child.name.empty() || child.types.empty() || (child.maximum && *child.maximum < child.minimum))
                throw std::invalid_argument("invalid child declaration");
            const auto name = impl_->intern(child.name);
            if (std::find(seen.begin(), seen.end(), name) != seen.end()) throw std::invalid_argument("duplicate child declaration");
            seen.push_back(name);
            for (std::size_t j = 0; j != impl_->records[i].fields->size(); ++j)
                if (impl_->records[i].fields->definition(impl_->records[i].fields->field(j)).name == child.name)
                    throw std::invalid_argument("field and child names must differ");
            Owned owned{name, {}, child.minimum, child.maximum};
            for (const auto& type : child.types) {
                const auto id = impl_->type(type);
                if (std::find(owned.types.begin(), owned.types.end(), id) != owned.types.end())
                    throw std::invalid_argument("duplicate allowed child type");
                owned.types.push_back(id);
            }
            impl_->records[i].children.push_back(std::move(owned));
        }
        auto& compiled = impl_->records[i];
        compiled.validate = records[i].validate;
        compiled.reference_inputs = records[i].reference_inputs;
        for (const auto& projection : records[i].projections) {
            const auto& field = compiled.fields->definition(compiled.fields->field(projection.name));
            if (!field.nullable || !projection.calculate || field.kind == FieldKind::reference
                    || field.kind == FieldKind::integer_or_reference
                    || std::any_of(compiled.projections.begin(), compiled.projections.end(), [&](const auto& item) {
                        return item.name == projection.name;
                    })) throw std::invalid_argument("a field projection requires a unique nullable scalar");
            compiled.projections.push_back(projection);
            impl_->has_projections = true;
        }
        compiled.projection_dependents = records[i].projection_dependents;
        for (const auto& name : compiled.reference_inputs) (void)compiled.fields->field(name);
        if (records[i].references.size() >= no_kind || records[i].computed.size() >= no_kind)
            throw std::length_error("too many relationship/property definitions");
        for (const auto& reference : records[i].references) {
            if (reference.types.empty()) throw std::invalid_argument("reference requires target types");
            compiled.reference_names.emplace(reference.name, static_cast<std::uint16_t>(compiled.references.size()));
            Definition::Link link{reference.name, compiled.fields->field(reference.name), {},
                reference.scope.empty() ? no_kind : impl_->type(reference.scope), reference.required, reference.selection, reference.validate, reference.indexed};
            if (reference.indexed) {
                impl_->has_indexed_choices = true;
                const auto& choice = *reference.indexed;
                if (!reference.selection || reference.required || choice.field.empty() || choice.cleared >= choice.offset)
                    throw std::invalid_argument("indexed choices require a scalar name, selection scope and literal clearing value");
                if (choice.active_if) {
                    const auto field = compiled.fields->field(choice.active_if->name);
                    const auto& definition = compiled.fields->definition(field);
                    if (definition.kind == FieldKind::reference || definition.kind == FieldKind::integer_or_reference)
                        throw std::invalid_argument("choice activation requires a stored scalar");
                    detail::validate_plain_value(choice.active_if->value);
                    if (std::find(compiled.reference_inputs.begin(), compiled.reference_inputs.end(), choice.active_if->name) == compiled.reference_inputs.end())
                        compiled.reference_inputs.push_back(choice.active_if->name);
                }
                compiled.has_prefix_choices |= choice.prefix.has_value();
                records[i].computed.push_back({choice.field, Calculation::indexed_choice, reference.name, "Index", choice.offset, choice.cleared});
            }
            if (reference.selection) {
                const auto& selection = *reference.selection;
                if (selection.kind.empty() || (selection.root && (!selection.ancestor.empty() || !selection.through.empty()))
                        || (selection.parents && (selection.root || !selection.ancestor.empty())))
                    throw std::invalid_argument("invalid selection scope");
                if (!selection.ancestor.empty()) (void)impl_->type(selection.ancestor);
                compiled.has_selections = true;
            }
            for (const auto& type : reference.types) {
                const auto id = impl_->type(type);
                link.types.push_back(id);
                impl_->records[id].can_be_target = true;
            }
            compiled.references.push_back(std::move(link));
        }
        for (const auto& computed : records[i].computed) {
            detail::validate_plain_value(computed.fallback);
            switch (computed.calculation) {
            case Calculation::ordinal: case Calculation::child_count: case Calculation::reference_ordinal:
            case Calculation::reference_property: case Calculation::reference_selector: case Calculation::selection_property:
            case Calculation::ancestor_property: case Calculation::related_property:
            case Calculation::function: case Calculation::indexed_choice: break;
            default: throw std::invalid_argument("unknown computed operation");
            }
            if (computed.name.empty() || compiled.computed_names.contains(computed.name))
                throw std::invalid_argument("computed property requires a distinct nonempty name");
            for (std::size_t j = 0; j != compiled.fields->size(); ++j)
                if (compiled.fields->definition(compiled.fields->field(j)).name == computed.name)
                    throw std::invalid_argument("computed property cannot duplicate stored data");
            for (const auto& child : records[i].children)
                if (child.name == computed.name) throw std::invalid_argument("computed and child names must differ");
            if (computed.calculation == Calculation::child_count)
                (void)impl_->child(static_cast<std::uint16_t>(i), impl_->name(computed.source));
            else if (forwards_property(computed.calculation))
                (void)impl_->type(computed.source);
            else if (computed.calculation != Calculation::ordinal && computed.calculation != Calculation::function && !compiled.reference_names.contains(computed.source))
                throw std::invalid_argument("computed property selects an undeclared reference");
            if ((computed.calculation == Calculation::reference_property || computed.calculation == Calculation::reference_selector
                    || computed.calculation == Calculation::selection_property || forwards_property(computed.calculation))
                    && computed.property.empty()) throw std::invalid_argument("computed property requires a property name");
            if ((computed.calculation == Calculation::function) != (computed.calculate != nullptr))
                throw std::invalid_argument("function calculation requires exactly one native evaluator");
            if ((computed.calculation == Calculation::related_property) != (computed.owner != nullptr))
                throw std::invalid_argument("related property requires exactly one native owner resolver");
            if (computed.calculation == Calculation::indexed_choice
                    && !compiled.references.at(compiled.reference_names.at(computed.source)).indexed)
                throw std::invalid_argument("indexed property requires an indexed choice declaration");
            compiled.computed_names.emplace(computed.name, static_cast<std::uint16_t>(compiled.computed.size()));
            compiled.computed.push_back(computed);
        }
    }
    for (const auto& record : impl_->records) for (const auto& computed : record.computed)
        if (computed.calculation == Calculation::reference_property || computed.calculation == Calculation::selection_property
                || forwards_property(computed.calculation)) {
            const auto types = forwards_property(computed.calculation)
                ? std::vector<std::uint16_t>{impl_->type(computed.source)}
                : record.references.at(record.reference_names.at(computed.source)).types;
            std::optional<FieldKind> projection_kind;
            for (const auto type : types) {
                const auto& target = impl_->records[type];
                bool found = computed.calculation != Calculation::related_property &&
                    target.computed_names.contains(computed.property);
                for (std::size_t i = 0; i != target.fields->size(); ++i)
                    found |= target.fields->definition(target.fields->field(i)).name == computed.property;
                if (!found) throw std::invalid_argument("reference projection selects an undeclared target property");
                if (computed.calculation == Calculation::selection_property) {
                    const auto& reference = record.references.at(record.reference_names.at(computed.source));
                    if (!reference.selection) throw std::invalid_argument("selection projection needs a selection scope");
                    const auto field = target.fields->field(computed.property);
                    const auto kind = target.fields->definition(field).kind;
                    if (kind != FieldKind::integer && kind != FieldKind::text)
                        throw std::invalid_argument("selection projections require an integer or text property");
                    if (projection_kind && *projection_kind != kind)
                        throw std::invalid_argument("selection target properties have different kinds");
                    projection_kind = kind;
                    if ((kind == FieldKind::integer && !std::holds_alternative<std::int64_t>(computed.fallback))
                            || (kind == FieldKind::text && !std::holds_alternative<std::u16string>(computed.fallback)))
                        throw std::invalid_argument("selection projection requires a typed clearing value");
                    auto& guarded = impl_->records[type].guarded_properties;
                    if (std::find(guarded.begin(), guarded.end(), computed.property) == guarded.end()) guarded.push_back(computed.property);
                }
            }
        }
    for (std::size_t type = 0; type != impl_->records.size(); ++type)
        for (const auto& reference : impl_->records[type].references) if (reference.selection) {
            const auto& selection = *reference.selection;
            if (std::any_of(selection.path.begin(), selection.path.end(), [](const auto& name) { return name.empty(); }))
                throw std::invalid_argument("selection path requires nonempty child names");
            if (!selection.through.empty()) {
                std::vector<std::size_t> owners{selection.ancestor.empty() ? type : impl_->type(selection.ancestor)};
                for (auto levels = selection.parents; levels && !owners.empty(); --levels) {
                    std::vector<std::size_t> parents;
                    for (std::size_t candidate = 0; candidate < impl_->records.size(); ++candidate)
                        if (std::ranges::any_of(impl_->records[candidate].children, [&](const auto& child) {
                            return std::ranges::any_of(child.types, [&](const auto child_type) {
                                return std::ranges::find(owners, child_type) != owners.end();
                            });
                        })) parents.push_back(candidate);
                    owners = std::move(parents);
                }
                const auto scoped_link = [&](std::size_t owner) {
                    const auto& declared = impl_->records[owner];
                    const auto via = declared.reference_names.find(selection.through);
                    return via != declared.reference_names.end() && declared.references[via->second].selection;
                };
                if (owners.empty() || !std::ranges::all_of(owners, scoped_link))
                    throw std::invalid_argument("selection dependency requires a scoped selection reference");
            }
            if (reference.indexed && reference.indexed->prefix) {
                const auto& choice = *reference.indexed;
                const auto& prefix = *choice.prefix;
                if (selection.ancestor.empty() || choice.active_if || !choice.bind_ordinal || choice.optional || choice.offset != 0)
                    throw std::invalid_argument("prefix choices require a selection ancestor and zero-based integer codes");
                const auto owner = impl_->type(selection.ancestor);
                const auto kind = impl_->name(prefix.collection);
                const auto& collection = impl_->child(owner, kind);
                if (!collection.maximum || *collection.maximum != 1)
                    throw std::invalid_argument("prefix choices require a singleton link collection");
                for (const auto container : collection.types)
                    if (std::none_of(impl_->records[container].children.begin(), impl_->records[container].children.end(),
                            [&](const auto& child) { return std::find(child.types.begin(), child.types.end(), type) != child.types.end(); }))
                        throw std::invalid_argument("prefix link collection must declare the source type");
                auto& declared = impl_->records[owner];
                const auto& field = declared.fields->definition(declared.fields->field(prefix.last_active));
                if (!field.required || field.nullable || field.kind != FieldKind::integer)
                    throw std::invalid_argument("prefix limit must be a required integer");
                if (std::none_of(declared.prefix_limits.begin(), declared.prefix_limits.end(), [&](const auto& limit) {
                        return limit.collection == kind && limit.field == prefix.last_active;
                    })) declared.prefix_limits.push_back({kind, prefix.last_active});
            }
        }
}
Schema::~Schema() = default;

std::vector<std::string_view> Schema::record_types() const {
    std::vector<std::string_view> names;
    names.reserve(impl_->records.size());
    for (const auto& type : impl_->records) names.push_back(type.fields->name());
    return names;
}

std::vector<FieldDefinition> Schema::field_definitions(std::string_view type) const {
    const auto& layout = *impl_->records[impl_->type(type)].fields;
    std::vector<FieldDefinition> fields;
    fields.reserve(layout.size());
    for (std::size_t i = 0; i < layout.size(); ++i) fields.push_back(layout.definition(layout.field(i)));
    return fields;
}

std::vector<ComputedFieldDefinition> Schema::computed_fields(std::string_view type) const {
    const auto& declared = impl_->records[impl_->type(type)].computed;
    std::vector<ComputedFieldDefinition> fields;
    fields.reserve(declared.size());
    for (const auto& field : declared) {
        const auto calculation = field.calculation;
        const bool writable = (forwards_property(calculation) && !field.read_only) || calculation == Calculation::indexed_choice
            || calculation == Calculation::reference_selector || calculation == Calculation::selection_property;
        fields.push_back({field.name, writable});
    }
    return fields;
}

std::vector<ChildDefinition> Schema::child_definitions(std::string_view type) const {
    const auto& declared = impl_->records[impl_->type(type)].children;
    std::vector<ChildDefinition> children;
    children.reserve(declared.size());
    for (const auto& child : declared) {
        ChildDefinition definition{impl_->names[child.name], {}, child.minimum, child.maximum};
        definition.types.reserve(child.types.size());
        for (const auto target : child.types) definition.types.emplace_back(impl_->records[target].fields->name());
        children.push_back(std::move(definition));
    }
    return children;
}

std::vector<std::string_view> Schema::reference_targets(std::string_view type, std::string_view field) const {
    const auto& record = impl_->records[impl_->type(type)];
    const auto reference = record.reference_names.find(field);
    if (reference == record.reference_names.end()) return {};
    const auto& declared = record.references[reference->second].types;
    std::vector<std::string_view> targets;
    targets.reserve(declared.size());
    for (const auto target : declared) targets.push_back(impl_->records[target].fields->name());
    return targets;
}

class ModelStore : public std::enable_shared_from_this<ModelStore> {
public:
    struct Address {
        std::uint32_t source;
        std::uint16_t field;
        friend bool operator==(Address, Address) = default;
    };
    using Incoming = std::unordered_map<std::uint32_t, std::vector<Address>>;
    // One identity/location/ownership registry for the whole document. Numeric
    // rows contain no second stable-identity table or per-record containers.
    struct Node {
        std::uint32_t generation, row, parent = none, children = none, handles = 0;
        std::uint32_t subtree_handles = 0;
        std::uint16_t type, kind;
        std::uint32_t ordinal = 0; // Derived position within this kind in the parent sequence.
    };
    struct Children { std::vector<std::uint32_t> slots; std::uint32_t next = none; };
    std::shared_ptr<const Schema> schema;
    std::vector<detail::ValueRows> pools;
    std::vector<Node> nodes;
    std::vector<Children> lists;
    std::uint64_t ownership_revision = 0;
    std::uint32_t free_node = none, free_list = none, root = none;
    std::size_t live_count = 0;
    Incoming incoming;
    // Only records with selected-definition relationships, not every geometry
    // row. This derived index bounds dependent-scope checks to actual choices.
    std::vector<std::uint32_t> selection_sources;
    unsigned callback_depth = 0;
    std::vector<std::pair<std::uint32_t, std::uint16_t>> active_calculations;
    std::uint32_t constructing_root = none;

    void mutable_operation() const {
        if (callback_depth) throw std::logic_error("native validation and calculation callbacks must not mutate the model");
    }
    struct CallbackScope {
        ModelStore& store;
        explicit CallbackScope(ModelStore& owner) : store(owner) {
            if (store.callback_depth == std::numeric_limits<unsigned>::max()) throw std::length_error("callback depth exhausted");
            ++store.callback_depth;
        }
        ~CallbackScope() { --store.callback_depth; }
    };
    void check_record(std::uint32_t slot, const Preview& view = {}) {
        check_choices(slot, view);
        if (const auto validate = definition(slot).validate) {
            const CallbackScope callback(*this);
            validate(ValidationView{this, &view}, Record{shared_from_this(), slot});
        }
    }
    const ProjectedField* projection_for(std::uint32_t slot, std::string_view name) const {
        const auto& projections = definition(slot).projections;
        const auto found = std::find_if(projections.begin(), projections.end(), [&](const auto& field) { return field.name == name; });
        return found == projections.end() ? nullptr : &*found;
    }
    std::optional<Value> projected(std::uint32_t slot, const ProjectedField& field, const Preview& view = {}) {
        const CallbackScope callback(*this);
        return field.calculate(ValidationView{this, &view}, Record{shared_from_this(), slot});
    }
    static void clear_projected_storage(detail::ValueRows& rows, std::uint32_t row, detail::Field field) {
        if (rows.layout().definition(field).required) rows.set(row, field, Null{});
        else if (rows.has(row, field)) rows.remove(row, field);
    }
    void reconcile_projections(std::vector<detail::RecordEdit>& edits, const Preview& view, std::span<const Record> sources) {
        std::vector<detail::RecordEdit> changes;
        for (const auto& source : sources) {
            const auto& node = check(source);
            const auto slot = source.slot_;
            if (std::any_of(changes.begin(), changes.end(), [&](const auto& change) { return change.slot == slot; })) continue;
            detail::RecordEdit change{slot, {}};
            const auto& rows = pools[node.type];
            for (const auto& field : definition(slot).projections) {
                if (proposed(slot, field.name, view)) continue;
                auto before = projected(slot, field);
                const auto active = projected(slot, field, view).has_value();
                if (active == before.has_value()) continue;
                if (active && !rows.has(node.row, rows.layout().field(field.name))) continue;
                change.values.push_back({field.name, active ? Value{Null{}} : std::move(*before)});
            }
            if (!change.values.empty()) changes.push_back(std::move(change));
        }
        for (auto& change : changes) {
            const auto found = std::find_if(edits.begin(), edits.end(), [&](const auto& edit) { return edit.slot == change.slot; });
            if (found == edits.end()) edits.push_back(std::move(change));
            else found->values.insert(found->values.end(), std::make_move_iterator(change.values.begin()),
                                      std::make_move_iterator(change.values.end()));
        }
    }
    void prepare_moved_projections(std::uint32_t slot, Preview& view, std::vector<detail::RecordEdit>& edits) {
        if (!definitions().has_projections) return;
        std::vector<Record> sources;
        std::vector<std::uint32_t> pending{slot};
        while (!pending.empty()) {
            const auto current = pending.back();
            pending.pop_back();
            if (!definition(current).projections.empty()) sources.push_back(Record{shared_from_this(), current});
            for (const auto child : children(current)) pending.push_back(child);
        }
        reconcile_projections(edits, view, sources);
        view.related = edits;
    }

    explicit ModelStore(std::shared_ptr<const Schema> declarations) : schema(std::move(declarations)) {
        if (!schema) throw std::invalid_argument("document requires a schema");
        pools.reserve(schema->impl_->records.size());
        for (const auto& record : schema->impl_->records) pools.emplace_back(record.fields);
    }
    const Schema::Impl& definitions() const noexcept { return *schema->impl_; }
    bool valid(std::uint32_t slot, std::uint32_t generation) const noexcept {
        return slot < nodes.size() && (generation & 1u) && nodes[slot].generation == generation;
    }
    Node& check(const Record& record) {
        if (record.store_.get() != this || !valid(record.slot_, record.generation_))
            throw std::out_of_range("record is deleted or belongs to another document");
        return nodes[record.slot_];
    }
    const Node& check(const Record& record) const { return const_cast<ModelStore*>(this)->check(record); }
    const std::vector<std::uint32_t>& children(std::uint32_t slot) const noexcept {
        static const std::vector<std::uint32_t> empty;
        return nodes[slot].children == none ? empty : lists[nodes[slot].children].slots;
    }
    std::vector<std::uint32_t>& ensure_children(std::uint32_t slot, std::size_t wanted) {
        if (nodes[slot].children == none) {
            auto index = free_list;
            if (index == none) {
                if (lists.size() >= none) throw std::length_error("too many child sequences");
                capacity(lists, lists.size() + 1);
                index = static_cast<std::uint32_t>(lists.size());
                // Reserve before registering even an empty sequence on a node.
                Children prepared;
                capacity(prepared.slots, wanted);
                lists.push_back(std::move(prepared));
            } else {
                capacity(lists[index].slots, wanted);
                free_list = lists[index].next;
            }
            nodes[slot].children = index;
        } else capacity(lists[nodes[slot].children].slots, wanted);
        return lists[nodes[slot].children].slots;
    }
    void release_list(std::uint32_t index) noexcept {
        std::vector<std::uint32_t>{}.swap(lists[index].slots);
        lists[index].next = free_list;
        free_list = index;
    }
    std::size_t count(std::uint32_t slot, std::uint16_t kind, std::uint32_t except = none) const noexcept {
        const auto& owned = children(slot);
        for (auto it = owned.rbegin(); it != owned.rend(); ++it) {
            const auto& child = nodes[*it];
            if (child.kind == kind) {
                const bool excluded = except != none && nodes[except].parent == slot && nodes[except].kind == kind;
                return static_cast<std::size_t>(child.ordinal) + 1 - excluded;
            }
        }
        return 0;
    }
    const Definition& definition(std::uint32_t slot) const noexcept { return definitions().records[nodes[slot].type]; }
    std::uint32_t anchor(std::uint32_t slot, std::uint16_t type,
                         std::uint32_t moving = none, std::uint32_t new_parent = none) const noexcept {
        auto last = slot;
        while (slot != none) {
            if (type != no_kind && nodes[slot].type == type) return slot;
            last = slot;
            slot = slot == moving ? new_parent : nodes[slot].parent;
        }
        return type == no_kind ? last : none;
    }
    const Value* proposed(std::uint32_t slot, std::string_view field, const Preview& view) const noexcept {
        if (slot == view.edited) for (const auto& value : view.values) if (value.name == field) return &value.value;
        for (const auto& edit : view.related) if (edit.slot == slot)
            for (const auto& value : edit.values) if (value.name == field) return &value.value;
        return nullptr;
    }
    std::uint32_t property_owner(std::uint32_t slot, const ComputedField& property, const Preview& view = {}) const {
        const auto type = definitions().type(property.source);
        if (property.calculation == Calculation::related_property) {
            auto& store = *const_cast<ModelStore*>(this);
            const CallbackScope callback(store);
            const auto owner = property.owner(ValidationView{&store, &view}, Record{store.shared_from_this(), slot});
            if (!owner) return none;
            if (check(*owner).type != type) throw ReferenceError("related property selected the wrong record type");
            return owner->slot_;
        }
        // Strict ancestry changes with ownership and needs no resident index.
        const auto parent = slot == view.moving ? view.parent : nodes[slot].parent;
        return parent == none ? none : anchor(parent, type, view.moving, view.parent);
    }
    const FieldDefinition& field_definition(std::uint16_t type, std::string_view name) const {
        std::vector<std::pair<std::uint16_t, std::string_view>> visited;
        for (;;) {
            const auto& declared = definitions().records[type];
            const auto found = declared.computed_names.find(name);
            if (found == declared.computed_names.end()) {
                const auto& layout = pools[type].layout();
                return layout.definition(layout.field(name));
            }
            const auto& property = declared.computed[found->second];
            if (!forwards_property(property.calculation))
                throw std::invalid_argument("calculated property has no stored tuple declaration");
            const auto key = std::pair{type, name};
            if (std::find(visited.begin(), visited.end(), key) != visited.end())
                throw std::invalid_argument("forwarding declarations do not reach a stored field");
            visited.push_back(key);
            type = definitions().type(property.source);
            name = property.property;
        }
    }
    std::optional<detail::TargetId> selected(std::uint32_t slot, const Definition::Link& rule, const Preview& view) const {
        if (slot == view.edited && view.removed == rule.name) return std::nullopt;
        if (const auto* value = proposed(slot, rule.name, view)) {
            if (const auto* record = std::get_if<Record>(value)) {
                (void)check(*record); return detail::TargetId{record->slot_, record->generation_};
            }
            return std::nullopt;
        }
        return pools[nodes[slot].type].reference(nodes[slot].row, rule.field);
    }
    Value unselected(std::uint32_t slot, const Definition::Link& rule, const Preview& view) const {
        if (slot == view.edited && view.removed == rule.name) return Null{};
        if (const auto* value = proposed(slot, rule.name, view)) return *value;
        if (rule.indexed && !pools[nodes[slot].type].has(nodes[slot].row, rule.field)) return Null{};
        return pools[nodes[slot].type].get(nodes[slot].row, rule.field);
    }
    std::uint32_t preview_parent(std::uint32_t slot, const Preview& view) const noexcept {
        return slot == view.moving ? view.parent : nodes[slot].parent;
    }
    std::uint16_t preview_kind(std::uint32_t slot, const Preview& view) const noexcept {
        return slot == view.moving && view.kind != no_kind ? view.kind : nodes[slot].kind;
    }
    std::size_t projected_ordinal(std::uint32_t slot, const Preview& view) const noexcept {
        if (view.moving == none) return ordinal(slot);
        const auto parent = preview_parent(slot, view);
        const auto kind = preview_kind(slot, view);
        if (parent == none) return 0;
        const bool inserted = view.parent == parent && preview_kind(view.moving, view) == kind;
        const auto insertion = inserted ? view.ordinal.value_or(count(parent, kind, view.moving)) : 0;
        if (slot == view.moving) return insertion;
        auto position = ordinal(slot);
        if (nodes[view.moving].parent == parent && nodes[view.moving].kind == kind && ordinal(view.moving) < position) --position;
        return position + (inserted && insertion <= position);
    }
    bool choice_active(std::uint32_t slot, const Definition::Link& rule, const Preview& view = {}) const {
        const auto& choice = *rule.indexed;
        if (choice.prefix) {
            const auto collection = preview_parent(slot, view);
            if (collection == none || preview_kind(collection, view) != definitions().name(choice.prefix->collection)) return false;
            const auto owner = preview_parent(collection, view);
            if (owner == none || nodes[owner].type != definitions().type(rule.selection->ancestor)) return false;
            const auto& rows = pools[nodes[owner].type];
            const auto* replacement = proposed(owner, choice.prefix->last_active, view);
            const auto limit = replacement ? std::get<std::int64_t>(*replacement)
                : rows.integer(nodes[owner].row, rows.layout().field(choice.prefix->last_active));
            if (limit < 0) return false;
            const auto extra = view.moving != none && view.parent == collection && nodes[view.moving].parent != collection;
            const auto maximum = children(collection).size() + extra;
            return static_cast<std::uint64_t>(limit) + 1 >= maximum
                || projected_ordinal(slot, view) <= static_cast<std::uint64_t>(limit);
        }
        if (choice.active_if) {
            const auto& input = *choice.active_if;
            if (slot == view.edited && view.removed == input.name) return false;
            const auto* replacement = proposed(slot, input.name, view);
            const auto& rows = pools[nodes[slot].type];
            const auto field = rows.layout().field(input.name);
            if (!replacement && !rows.has(nodes[slot].row, field)) return false;
            const auto& value = replacement ? *replacement : rows.get(nodes[slot].row, field);
            if (static_cast<const ValueStorage&>(value) != static_cast<const ValueStorage&>(input.value)) return false;
        }
        if (!choice.condition) return true;
        auto& owner = *const_cast<ModelStore*>(this);
        const CallbackScope callback(owner);
        return choice.condition(ValidationView{&owner, &view}, Record{owner.shared_from_this(), slot});
    }
    std::uint32_t selection_owner(std::uint32_t slot, const SelectionScope& scope, const Preview& view) const {
        if (scope.parents) {
            for (auto levels = scope.parents; levels && slot != none; --levels) slot = preview_parent(slot, view);
            return slot;
        }
        if (scope.root) return anchor(slot, no_kind, view.moving, view.parent);
        if (scope.ancestor.empty()) return slot;
        return anchor(slot, definitions().type(scope.ancestor), view.moving, view.parent);
    }
    bool choice_has_owner(std::uint32_t slot, const Definition::Link& rule, const Preview& view = {}) const {
        return selection_owner(slot, *rule.selection, view) != none;
    }
    Value resolve_choice(std::uint32_t slot, const Definition::Link& rule, std::int64_t code, const Preview& view = {}) {
        const auto& choice = *rule.indexed;
        if (!choice.bind_ordinal || (!choice.prefix && code < choice.offset) || !choice_active(slot, rule, view)
                || !choice_has_owner(slot, rule, view)) return code;
        if (code < choice.offset) return UnresolvedReference{{{"Index", code}}};
        const auto lookup = lookup_scope(slot, rule, view);
        if (lookup.available) {
            auto wanted = static_cast<std::uint64_t>(code) - static_cast<std::uint64_t>(choice.offset);
            auto target = none;
            if (view.moving != none && (view.parent == lookup.owner || nodes[view.moving].parent == lookup.owner)) {
                const auto values = ValidationView{this, &view}.children(Record{shared_from_this(), lookup.owner}, rule.selection->kind);
                if (wanted < values.size()) target = values[static_cast<std::size_t>(wanted)].slot_;
            } else {
                const auto kind = definitions().name(rule.selection->kind);
                const auto& declarations = definition(lookup.owner).children;
                const auto& values = children(lookup.owner);
                if (declarations.size() == 1 && declarations.front().name == kind) {
                    if (wanted < values.size()) target = values[static_cast<std::size_t>(wanted)];
                } else for (const auto candidate : values)
                    if (nodes[candidate].kind == kind && wanted-- == 0) { target = candidate; break; }
            }
            if (target != none && std::find(rule.types.begin(), rule.types.end(), nodes[target].type) != rule.types.end())
                return Record{shared_from_this(), target};
        }
        return UnresolvedReference{{{"Index", code}}};
    }
    void check_choices(std::uint32_t slot, const Preview& view = {}) const {
        for (const auto& rule : definition(slot).references) if (rule.indexed) {
            if (selected(slot, rule, view)) {
                if (!choice_active(slot, rule, view)) throw ReferenceError("selected choice is inactive");
                continue;
            }
            const auto current = unselected(slot, rule, view);
            if (const auto* literal = std::get_if<std::int64_t>(&current)) {
                if (rule.indexed->bind_ordinal && !rule.indexed->prefix && *literal >= rule.indexed->offset
                        && choice_active(slot, rule, view) && choice_has_owner(slot, rule, view))
                    throw ReferenceError("active indexed choice must be bound to identity or an unavailable selection");
            } else if (const auto* missing = std::get_if<UnresolvedReference>(&current)) {
                if (!choice_active(slot, rule, view) || !choice_has_owner(slot, rule, view)
                        || missing->selector.size() != 1 || missing->selector.front().name != "Index"
                        || !std::holds_alternative<std::int64_t>(missing->selector.front().value)
                        || (rule.indexed->bind_ordinal && !rule.indexed->prefix
                            && std::get<std::int64_t>(missing->selector.front().value) < rule.indexed->offset))
                    throw ReferenceError("unavailable indexed choice requires its active owning scope and encoded index");
            }
        }
    }
    enum class ChoiceActivation { all, newly_active, ordinary };
    std::vector<detail::RecordEdit> activated_choices(std::uint32_t root_slot, const Preview& view = {},
                                                       ChoiceActivation mode = ChoiceActivation::all) {
        std::vector<detail::RecordEdit> edits;
        if (!definitions().has_indexed_choices) return edits;
        const auto collect_choices = [&](std::uint32_t slot) {
            for (const auto& rule : definition(slot).references) if (rule.indexed && rule.indexed->bind_ordinal && !selected(slot, rule, view)) {
                if (rule.indexed->prefix && (mode == ChoiceActivation::ordinary
                        || (mode == ChoiceActivation::newly_active && choice_active(slot, rule)))) continue;
                const auto current = unselected(slot, rule, view);
                if (const auto* literal = std::get_if<std::int64_t>(&current)) {
                    auto next = resolve_choice(slot, rule, *literal, view);
                    if (static_cast<const ValueStorage&>(next) != static_cast<const ValueStorage&>(current)) {
                        if (edits.empty() || edits.back().slot != slot) edits.push_back({slot, {}});
                        edits.back().values.push_back({rule.name, std::move(next)});
                    }
                }
            }
        };
        if (root_slot == root && view.moving == none) {
            for (const auto slot : selection_sources)
                if (within(slot, root_slot)) collect_choices(slot);
            return edits;
        }
        std::vector<std::uint32_t> pending{root_slot};
        while (!pending.empty()) {
            const auto slot = pending.back();
            pending.pop_back();
            collect_choices(slot);
            for (const auto child : children(slot)) pending.push_back(child);
        }
        return edits;
    }
    void append_prefix_choices(std::uint32_t collection, const Preview& view, std::vector<detail::RecordEdit>& edits) {
        if (collection == none) return;
        for (const auto source : children(collection)) {
            if (source == view.moving || !definition(source).has_prefix_choices) continue;
            detail::RecordEdit edit{source, {}};
            for (const auto& rule : definition(source).references) if (rule.indexed && rule.indexed->prefix
                    && !proposed(source, rule.name, view) && !choice_active(source, rule) && choice_active(source, rule, view)
                    && !selected(source, rule, view)) {
                const auto value = unselected(source, rule, view);
                if (const auto* literal = std::get_if<std::int64_t>(&value))
                    edit.values.push_back({rule.name, resolve_choice(source, rule, *literal, view)});
            }
            if (!edit.values.empty()) edits.push_back(std::move(edit));
        }
    }
    void append_prefix_sibling_choices(const Preview& view, std::vector<detail::RecordEdit>& edits) {
        if (!definition(view.moving).has_prefix_choices) return;
        const auto before = nodes[view.moving].parent;
        append_prefix_choices(before, view, edits);
        if (view.parent != before) append_prefix_choices(view.parent, view, edits);
    }
    struct Lookup { std::uint32_t owner; bool available; bool missing_path = false; };
    std::uint32_t singleton(std::uint32_t owner, std::uint16_t kind, const Preview& view, bool optional) const {
        std::uint32_t found = none;
        const auto consider = [&](std::uint32_t child) {
            if (child == view.moving && view.parent != owner) return;
            const auto child_kind = child == view.moving && view.kind != no_kind ? view.kind : nodes[child].kind;
            if (child_kind != kind) return;
            if (found != none) throw ReferenceError("selection path is not a singleton");
            found = child;
        };
        for (const auto child : children(owner)) consider(child);
        if (view.moving != none && view.parent == owner && nodes[view.moving].parent != owner) consider(view.moving);
        if (found == none && !optional) throw ReferenceError("selection path is unavailable");
        return found;
    }
    Lookup lookup_scope(std::uint32_t source, const Definition::Link& initial, const Preview& view = {}) const {
        auto* rule = &initial;
        bool available = true;
        std::vector<std::pair<std::uint32_t, const Definition::Link*>> visited;
        for (;;) {
            if (!rule->selection) throw ReferenceError("selection has no declared lookup scope");
            const auto location = std::pair{source, rule};
            if (std::find(visited.begin(), visited.end(), location) != visited.end())
                throw ReferenceError("cyclic selection scope");
            visited.push_back(location);
            const auto& selection = *rule->selection;
            auto owner = selection_owner(source, selection, view);
            if (owner == none) throw ReferenceError("selection owner is unavailable");
            if (!selection.through.empty()) {
                const auto& declared = definition(owner);
                const auto found = declared.reference_names.find(selection.through);
                if (found == declared.reference_names.end()) throw ReferenceError("selection owner lacks its dependency");
                const auto& via = declared.references[found->second];
                if (const auto target = selected(owner, via, view)) {
                    if (!valid(target->slot, target->generation)) throw ReferenceError("selection scope target was deleted");
                    owner = target->slot;
                } else {
                    // A missing parent choice still has a lookup collection to
                    // guard. Its own scope supplies that fallback recursively.
                    source = owner; rule = &via; available = false; continue;
                }
            }
            for (const auto& name : selection.path) {
                const auto next = singleton(owner, definitions().name(name), view, selection.allow_missing_path);
                if (next == none) return {owner, false, true};
                owner = next;
            }
            return {owner, available};
        }
    }
    void check_selections(const Preview& view = {}, bool deleting = false, bool copied_attachment = false) const {
        for (const auto source : selection_sources) {
            if (deleting && within(source, view.moving)) continue;
            for (const auto& rule : definition(source).references) if (rule.selection) {
                if (const auto target = selected(source, rule, view)) {
                    check_link(source, *target, rule, view.moving, view.parent, view.kind, &view);
                    continue;
                }
                const auto value = unselected(source, rule, view);
                if (!std::holds_alternative<UnresolvedReference>(value)) continue;
                if (rule.indexed && rule.indexed->prefix && !choice_active(source, rule, view))
                    throw ReferenceError("release the unavailable choice before moving it out of its active prefix");
                const auto after = lookup_scope(source, rule, view);
                if (proposed(source, rule.name, view)) continue; // Deliberately replaced selection.
                if (copied_attachment && within(source, view.moving)) continue; // Scope was checked against the source copy.
                const auto before = lookup_scope(source, rule);
                if (before.owner != after.owner || before.missing_path != after.missing_path)
                    throw ReferenceError("resolve or clear an unavailable selection before changing its scope");
                if (before.missing_path) continue;
                // Guard changes to the collection's eligible definitions.
                // Editing descendants of a definition leaves its identity and
                // membership in this candidate set intact.
                if (view.moving != none) {
                    const auto& object = nodes[view.moving];
                    const auto kind = definitions().name(rule.selection->kind);
                    const auto next_kind = view.kind == no_kind ? object.kind : view.kind;
                    const bool eligible = std::find(rule.types.begin(), rule.types.end(), object.type) != rule.types.end();
                    const bool was_candidate = eligible && object.parent == before.owner && object.kind == kind;
                    const bool is_candidate = eligible && !deleting && view.parent == after.owner && next_kind == kind;
                    if (was_candidate != is_candidate)
                        throw ReferenceError("resolve unavailable selections before changing their definitions");
                }
                if (view.edited != none && within(view.edited, before.owner)) {
                    const auto& guarded = definition(view.edited).guarded_properties;
                    for (const auto& item : view.values)
                        if (std::find(guarded.begin(), guarded.end(), item.name) != guarded.end())
                            throw ReferenceError("resolve unavailable selections before editing their definitions");
                    if (!view.removed.empty() && std::find(guarded.begin(), guarded.end(), view.removed) != guarded.end())
                        throw ReferenceError("resolve unavailable selections before removing their definition properties");
                }
                for (const auto& edit : view.related) if (within(edit.slot, before.owner)) {
                    const auto& guarded = definition(edit.slot).guarded_properties;
                    for (const auto& item : edit.values)
                        if (std::find(guarded.begin(), guarded.end(), item.name) != guarded.end())
                            throw ReferenceError("resolve unavailable selections before editing their definitions");
                }
            }
        }
    }
    void check_link(std::uint32_t source, detail::TargetId target, const Definition::Link& rule,
                    std::uint32_t moving = none, std::uint32_t parent = none,
                    std::uint16_t new_kind = no_kind, const Preview* proposed_view = nullptr, bool domain = true) const {
        if (!valid(target.slot, target.generation)) throw ReferenceError("reference target is no longer available");
        if (rule.indexed && !choice_active(source, rule, proposed_view ? *proposed_view : Preview{}))
            throw ReferenceError("selected choice is inactive");
        if (std::find(rule.types.begin(), rule.types.end(), nodes[target.slot].type) == rule.types.end())
            throw ReferenceError("reference target has an incompatible type");
        if (anchor(source, no_kind, moving, parent) != anchor(target.slot, no_kind, moving, parent))
            throw ReferenceError("reference crosses ownership trees");
        const auto scope = anchor(source, rule.scope, moving, parent);
        if (scope == none || scope != anchor(target.slot, rule.scope, moving, parent))
            throw ReferenceError("reference target is outside its declared scope");
        if (rule.selection) {
            const Preview view = proposed_view ? *proposed_view : Preview{none, {}, moving, parent, new_kind};
            const auto lookup = lookup_scope(source, rule, view);
            const auto target_parent = target.slot == view.moving ? view.parent : nodes[target.slot].parent;
            const auto target_kind = target.slot == view.moving && view.kind != no_kind ? view.kind : nodes[target.slot].kind;
            if (!lookup.available || target_parent != lookup.owner || target_kind != definitions().name(rule.selection->kind))
                throw ReferenceError("selection target must belong to the selected parent definition");
        }
        if (domain && rule.validate) {
            const auto view = proposed_view ? *proposed_view : Preview{none, {}, moving, parent, new_kind};
            auto& owner = *const_cast<ModelStore*>(this);
            const CallbackScope callback(owner);
            rule.validate(ValidationView{&owner, &view}, Record{owner.shared_from_this(), source}, Record{owner.shared_from_this(), target.slot});
        }
    }
    std::size_t ordinal(std::uint32_t slot) const noexcept {
        return nodes[slot].ordinal;
    }
    std::string path(std::uint32_t slot) const {
        std::vector<std::string> parts;
        for (auto current = slot; nodes[current].parent != none; current = nodes[current].parent) {
            const auto& kind = definitions().names[nodes[current].kind];
            parts.push_back(std::string(kind) + "[" + std::to_string(ordinal(current) + 1) + "]");
        }
        std::string result;
        for (auto i = parts.rbegin(); i != parts.rend(); ++i) { result.push_back('/'); result += *i; }
        return result.empty() ? "/" : result;
    }
    static std::int64_t offset(std::size_t value, std::int64_t addition) {
        const auto maximum = std::numeric_limits<std::int64_t>::max();
        if (value > static_cast<std::uint64_t>(maximum) || (addition > 0 && value > static_cast<std::uint64_t>(maximum - addition)))
            throw std::overflow_error("computed ordinal exceeds the integer domain");
        return static_cast<std::int64_t>(value) + addition;
    }
    std::uint32_t append_ordinal(std::uint32_t parent, std::uint16_t kind) const noexcept {
        return static_cast<std::uint32_t>(count(parent, kind));
    }
    static void pack_ordinal_value(const detail::ValueRows& rows, detail::Field field, Value& value,
                                   std::size_t position) {
        if (!rows.layout().definition(field).ordinal_on_null) return;
        rows.normalize(field, value);
        if (const auto* literal = std::get_if<std::int64_t>(&value); literal && *literal == offset(position, 0))
            value = Null{};
    }
    static void pack_ordinal_values(const detail::ValueRows& rows, std::span<detail::FieldValue> values,
                                    std::size_t position) {
        for (auto& value : values) pack_ordinal_value(rows, value.field, value.value, position);
    }
    Value get(std::uint32_t slot, std::string_view name) {
        std::vector<std::pair<std::uint32_t, std::string_view>> visited;
        for (;;) {
            const auto& declared = definition(slot);
            const auto computed = declared.computed_names.find(name);
            if (computed == declared.computed_names.end()) {
                if (const auto* projection = projection_for(slot, name))
                    if (auto value = projected(slot, *projection)) return std::move(*value);
                const auto& rows = pools[nodes[slot].type];
                const auto field = rows.layout().field(name);
                if (declared.reference_names.contains(name)) {
                    if (const auto selected = rows.reference(nodes[slot].row, field)) {
                        if (!valid(selected->slot, selected->generation)) throw ReferenceError("reference target is deleted");
                        return Record{shared_from_this(), selected->slot};
                    }
                    const auto& rule = declared.references.at(declared.reference_names.find(name)->second);
                    if (rule.indexed && (!rows.has(nodes[slot].row, field)
                            || std::holds_alternative<std::int64_t>(rows.get(nodes[slot].row, field)))) return Null{};
                }
                auto value = rows.get(nodes[slot].row, field);
                if (std::holds_alternative<Null>(value) && rows.layout().definition(field).ordinal_on_null)
                    return offset(ordinal(slot), 0);
                return value;
            }
            const auto location = std::pair{slot, name};
            if (std::find(visited.begin(), visited.end(), location) != visited.end())
                throw ReferenceError("cyclic computed property");
            visited.push_back(location);
            const auto& property = declared.computed[computed->second];
            if (property.calculation == Calculation::function) {
                const auto key = std::pair{slot, computed->second};
                if (std::find(active_calculations.begin(), active_calculations.end(), key) != active_calculations.end())
                    throw ReferenceError("cyclic native field calculation");
                capacity(active_calculations, active_calculations.size() + 1);
                active_calculations.push_back(key);
                struct Leave {
                    std::vector<std::pair<std::uint32_t, std::uint16_t>>& values;
                    ~Leave() { values.pop_back(); }
                } leave{active_calculations};
                const CallbackScope callback(*this);
                return property.calculate(Record{shared_from_this(), slot}, property);
            }
            if (property.calculation == Calculation::ordinal) return offset(ordinal(slot), property.offset);
            if (property.calculation == Calculation::child_count)
                return offset(count(slot, definitions().name(property.source)), property.offset);
            if (forwards_property(property.calculation)) {
                const auto owner = property_owner(slot, property);
                if (owner == none) return property.fallback;
                slot = owner;
                name = property.property;
                continue;
            }
            const auto& reference = declared.references.at(declared.reference_names.at(property.source));
            const auto& rows = pools[nodes[slot].type];
            if (property.calculation == Calculation::indexed_choice && reference.indexed->number_projection) {
                const CallbackScope callback(*this);
                const Preview current;
                if (auto value = reference.indexed->number_projection(ValidationView{this, &current},
                        Record{shared_from_this(), slot})) return std::move(*value);
            }
            const auto selected = rows.reference(nodes[slot].row, reference.field);
            if (property.calculation == Calculation::indexed_choice && !selected) {
                const auto current = rows.get(nodes[slot].row, reference.field);
                if (std::holds_alternative<std::int64_t>(current)) return current;
            }
            if (property.calculation == Calculation::reference_selector) {
                if (!selected) {
                    const auto value = rows.get(nodes[slot].row, reference.field);
                    if (const auto* unresolved = std::get_if<UnresolvedReference>(&value))
                        for (const auto& item : unresolved->selector) if (item.name == property.property) return item.value;
                }
                throw std::out_of_range("unresolved selector is absent");
            }
            if (!selected) {
                const auto value = rows.get(nodes[slot].row, reference.field);
                if (const auto* unresolved = std::get_if<UnresolvedReference>(&value)) {
                    if (property.calculation == Calculation::reference_ordinal || property.calculation == Calculation::selection_property
                            || property.calculation == Calculation::indexed_choice)
                        for (const auto& item : unresolved->selector) if (item.name == property.property) return item.value;
                    if (property.calculation == Calculation::selection_property) return property.fallback;
                    throw ReferenceError("computed property has an unresolved target");
                }
                return property.fallback;
            }
            if (!valid(selected->slot, selected->generation)) throw ReferenceError("reference target is deleted");
            if (property.calculation == Calculation::reference_ordinal || property.calculation == Calculation::indexed_choice)
                return offset(ordinal(selected->slot), property.offset);
            slot = selected->slot;
            name = property.property;
        }
    }

    struct Change { Address source; std::optional<detail::TargetId> before, after; };
    struct IndexPlan {
        struct Patch { std::uint32_t target; std::vector<Address> edges; };
        std::vector<Patch> patches;
        Incoming additions;
    };
    IndexPlan index_plan(std::span<const Change> changes) {
        IndexPlan plan;
        const auto patch = [&](std::uint32_t target) -> std::vector<Address>& {
            for (auto& item : plan.patches) if (item.target == target) return item.edges;
            const auto found = incoming.find(target);
            plan.patches.push_back({target, found == incoming.end() ? std::vector<Address>{} : found->second});
            return plan.patches.back().edges;
        };
        for (const auto& change : changes) {
            if (change.before == change.after) continue;
            if (change.before) {
                auto& edges = patch(change.before->slot);
                const auto found = std::find(edges.begin(), edges.end(), change.source);
                if (found == edges.end()) throw std::logic_error("incoming index is missing a current reference");
                edges.erase(found);
            }
            if (change.after) {
                auto& edges = patch(change.after->slot);
                if (std::find(edges.begin(), edges.end(), change.source) != edges.end())
                    throw std::logic_error("incoming index duplicates a reference");
                edges.push_back(change.source);
            }
        }
        for (auto& item : plan.patches)
            if (!incoming.contains(item.target) && !item.edges.empty()) plan.additions.emplace(item.target, std::move(item.edges));
        if (!plan.additions.empty()) incoming.reserve(incoming.size() + plan.additions.size());
        return plan;
    }
    void apply_index(IndexPlan& plan) noexcept {
        for (auto& item : plan.patches) {
            const auto found = incoming.find(item.target);
            if (found == incoming.end()) continue;
            if (item.edges.empty()) incoming.erase(found);
            else found->second.swap(item.edges);
        }
        // Nodes and bucket capacity were allocated during preflight. Matching
        // allocators and nonthrowing integer hashes make this a no-allocation
        // transfer; no callbacks or concurrent edits can intervene.
        while (!plan.additions.empty()) incoming.insert(plan.additions.extract(plan.additions.begin()));
    }
    std::vector<detail::FieldValue> fields(std::uint16_t type, std::span<const NamedValue> values,
                                         bool creating = false, bool remapping = false) const {
        const auto& layout = pools[type].layout();
        std::vector<detail::FieldValue> result;
        std::vector<detail::Field> seen;
        result.reserve(values.size());
        for (const auto& value : values) {
            std::string_view name = value.name;
            const auto& declared = definitions().records[type];
            const auto projection = declared.computed_names.find(name);
            const bool choice_scalar = projection != declared.computed_names.end()
                && declared.computed[projection->second].calculation == Calculation::indexed_choice;
            if (choice_scalar) name = declared.computed[projection->second].source;
            const auto destination = layout.field(name);
            if (std::find(seen.begin(), seen.end(), destination) != seen.end()) throw std::invalid_argument("duplicate field assignment");
            seen.push_back(destination);
            Value supplied = choice_scalar ? Value{choice_code(value.value)} : value.value;
            if (creating && !remapping && !choice_scalar) {
                const auto reference = declared.reference_names.find(name);
                if (reference != declared.reference_names.end()) if (const auto& choice = declared.references[reference->second].indexed) {
                    if (std::holds_alternative<std::int64_t>(supplied) || std::holds_alternative<double>(supplied))
                        throw ReferenceError("assign an indexed literal through its scalar property");
                    if (std::holds_alternative<Null>(supplied)) {
                        if (choice->optional) continue;
                        supplied = choice->cleared;
                    }
                }
            }
            if (!remapping) if (const auto* selected = std::get_if<Record>(&supplied)) (void)check(*selected);
            result.push_back({layout.field(name), std::move(supplied)});
        }
        if (creating) for (const auto& reference : definitions().records[type].references) {
            const bool supplied = std::any_of(result.begin(), result.end(), [&](const auto& item) { return item.field == reference.field; });
            if (!supplied && reference.indexed) {
                if (!reference.indexed->optional) result.push_back({reference.field, reference.indexed->cleared});
            } else if (!supplied && !reference.required) result.push_back({reference.field, Null{}});
        }
        return result;
    }
    void check_property_cycles(std::uint32_t source, const Preview& view = {}) const {
        for (const auto& initial : definition(source).computed) {
            if (initial.calculation != Calculation::reference_property && initial.calculation != Calculation::selection_property
                    && !forwards_property(initial.calculation)) continue;
            auto slot = source;
            std::string_view name = initial.name;
            std::vector<std::pair<std::uint32_t, std::string_view>> visited;
            for (;;) {
                const auto& declared = definition(slot);
                const auto computed = declared.computed_names.find(name);
                if (computed == declared.computed_names.end()) break;
                const auto& property = declared.computed[computed->second];
                if (property.calculation != Calculation::reference_property && property.calculation != Calculation::selection_property
                        && !forwards_property(property.calculation)) break;
                const auto location = std::pair{slot, name};
                if (std::find(visited.begin(), visited.end(), location) != visited.end())
                    throw ReferenceError("edit creates a cyclic computed property");
                visited.push_back(location);
                if (forwards_property(property.calculation)) {
                    slot = property_owner(slot, property, view);
                    if (slot == none) break;
                    name = property.property;
                    continue;
                }
                const auto& reference = declared.references.at(declared.reference_names.at(property.source));
                const auto target = selected(slot, reference, view);
                if (!target) break;
                slot = target->slot;
                name = property.property;
            }
        }
    }
    Value selection_scalar(const Definition::Link& reference, const ComputedField& property, const Value& value) const {
        const auto& layout = pools[reference.types.front()].layout();
        const auto kind = layout.definition(layout.field(property.property)).kind;
        if (kind == FieldKind::text && std::holds_alternative<std::u16string>(value)) return value;
        if (kind == FieldKind::integer) {
            if (std::holds_alternative<std::int64_t>(value)) return value;
            if (const auto* real = std::get_if<double>(&value); real && std::isfinite(*real)
                    && *real >= -0x1p63 && *real < 0x1p63 && std::trunc(*real) == *real)
                return static_cast<std::int64_t>(*real);
        }
        throw std::invalid_argument("selection key or label has an incompatible type");
    }
    struct SelectionEdit {
        std::uint16_t reference;
        std::vector<NamedValue> supplied;
        unsigned state = 0;
    };
    static std::int64_t choice_code(const Value& value) {
        if (const auto* integer = std::get_if<std::int64_t>(&value)) return *integer;
        if (const auto* real = std::get_if<double>(&value); real && std::isfinite(*real)
                && *real >= -0x1p63 && *real < 0x1p63 && std::trunc(*real) == *real)
            return static_cast<std::int64_t>(*real);
        throw std::invalid_argument("indexed choice requires an exact integer");
    }
    void resolve_choice_edits(std::span<detail::RecordEdit> records, const Preview& ownership = {}) {
        auto view = ownership;
        view.related = records;
        for (auto& record : records) for (const auto& rule : definition(record.slot).references) if (rule.indexed
                && !selected(record.slot, rule, view)) {
            const auto found = std::find_if(record.values.begin(), record.values.end(), [&](const auto& value) { return value.name == rule.name; });
            if (rule.indexed->prefix) {
                if (found == record.values.end()) continue;
                if (std::holds_alternative<Null>(found->value)) {
                    // Releasing an active cache link keeps its current code.
                    // It can then leave the active prefix in a separate edit.
                    found->value = get(record.slot, rule.indexed->field);
                    continue;
                }
            }
            const auto current = unselected(record.slot, rule, view);
            if (const auto* literal = std::get_if<std::int64_t>(&current)) {
                auto next = resolve_choice(record.slot, rule, *literal, view);
                if (static_cast<const ValueStorage&>(next) == static_cast<const ValueStorage&>(current)) continue;
                if (found == record.values.end()) record.values.push_back({rule.name, std::move(next)});
                else found->value = std::move(next);
            }
        }
    }
    void resolve_prefix_edits(std::vector<detail::RecordEdit>& records) {
        Preview view;
        view.related = records;
        std::vector<std::uint32_t> collections;
        for (const auto& edit : records)
            for (const auto& limit : definition(edit.slot).prefix_limits)
                if (proposed(edit.slot, limit.field, view)) {
                    const auto collection = singleton(edit.slot, limit.collection, view, true);
                    if (collection != none && std::find(collections.begin(), collections.end(), collection) == collections.end())
                        collections.push_back(collection);
                }
        std::vector<detail::RecordEdit> promotions;
        for (const auto collection : collections) append_prefix_choices(collection, view, promotions);
        for (auto& promotion : promotions) {
            const auto record = std::find_if(records.begin(), records.end(), [&](const auto& edit) { return edit.slot == promotion.slot; });
            if (record == records.end()) records.push_back(std::move(promotion));
            else record->values.insert(record->values.end(), std::make_move_iterator(promotion.values.begin()),
                                       std::make_move_iterator(promotion.values.end()));
        }
        view.related = records;
        for (const auto collection : collections)
            for (const auto source : children(collection))
                if (definition(source).has_prefix_choices) check_choices(source, view);
    }
    void resolve_selection_edits(std::span<detail::RecordEdit> records, std::span<std::vector<SelectionEdit>> edits) {
        Preview view;
        view.related = records;
        const auto finish = [&](auto&& recurse, std::size_t index, SelectionEdit& edit) -> void {
            if (edit.state == 2) return;
            if (edit.state == 1) throw ReferenceError("cyclic selection edit dependencies");
            edit.state = 1;
            const auto source = records[index].slot;
            auto& normalized = records[index].values;
            const auto& declared = definition(source);
            const auto& reference = declared.references[edit.reference];
            const auto& selection = *reference.selection;
            if (!selection.through.empty()) {
                const auto owner = selection.ancestor.empty() ? source : anchor(source, definitions().type(selection.ancestor));
                if (owner != none) for (std::size_t target = 0; target != records.size(); ++target)
                    if (records[target].slot == owner) {
                        const auto dependency = definition(owner).reference_names.at(selection.through);
                        for (auto& other : edits[target]) if (other.reference == dependency) recurse(recurse, target, other);
                    }
            }
            auto& result = std::find_if(normalized.begin(), normalized.end(), [&](const auto& item) { return item.name == reference.name; })->value;
            bool clearing = true;
            for (const auto& value : edit.supplied) {
                const auto projection = std::find_if(declared.computed.begin(), declared.computed.end(), [&](const auto& property) {
                    return property.calculation == Calculation::selection_property && property.source == reference.name && property.property == value.name;
                });
                clearing &= static_cast<const ValueStorage&>(value.value) == static_cast<const ValueStorage&>(projection->fallback);
            }
            if (clearing) result = Null{};
            else {
                const auto scope = lookup_scope(source, reference, view);
                const auto kind = definitions().name(selection.kind);
                std::uint32_t match = none;
                bool ambiguous = false;
                if (scope.available) for (const auto target : children(scope.owner)) {
                    if (nodes[target].kind != kind || std::find(reference.types.begin(), reference.types.end(), nodes[target].type) == reference.types.end()) continue;
                    const auto& rows = pools[nodes[target].type];
                    bool same = true;
                    for (const auto& value : edit.supplied) {
                        const auto* replacement = proposed(target, value.name, view);
                        const auto current = replacement ? *replacement : rows.get(nodes[target].row, rows.layout().field(value.name));
                        same &= static_cast<const ValueStorage&>(current) == static_cast<const ValueStorage&>(value.value);
                    }
                    if (same) { if (match != none) { ambiguous = true; break; } match = target; }
                }
                if (match != none && !ambiguous) result = Record{shared_from_this(), match};
                else {
                    UnresolvedReference unresolved;
                    for (const auto& property : declared.computed)
                        if (property.calculation == Calculation::selection_property && property.source == reference.name) {
                            if (std::any_of(unresolved.selector.begin(), unresolved.selector.end(), [&](const auto& item) { return item.name == property.property; })) continue;
                            const auto supplied = std::find_if(edit.supplied.begin(), edit.supplied.end(), [&](const auto& item) { return item.name == property.property; });
                            unresolved.selector.push_back({property.property, supplied == edit.supplied.end() ? property.fallback : supplied->value});
                        }
                    result = std::move(unresolved);
                }
            }
            edit.state = 2;
        };
        for (std::size_t index = 0; index != records.size(); ++index)
            for (auto& edit : edits[index]) finish(finish, index, edit);
    }
    std::vector<NamedValue> normalize_edit(std::uint32_t slot, std::span<const NamedValue> values, std::vector<SelectionEdit>& selection_edits) {
        const auto& declared = definition(slot);
        std::vector<NamedValue> normalized;
        std::vector<std::string_view> seen, selector_edits;
        std::vector<std::string_view> choices;
        normalized.reserve(values.size());
        for (const auto& value : values) {
            if (std::find(seen.begin(), seen.end(), value.name) != seen.end()) throw std::invalid_argument("duplicate field assignment");
            seen.push_back(value.name);
            const auto computed = declared.computed_names.find(value.name);
            if (computed == declared.computed_names.end()) {
                if (std::any_of(normalized.begin(), normalized.end(), [&](const auto& item) { return item.name == value.name; }))
                    throw std::invalid_argument("cannot assign a reference and its selector together");
                if (const auto ref = declared.reference_names.find(value.name); ref != declared.reference_names.end()
                        && declared.references[ref->second].indexed) {
                    if (std::find(choices.begin(), choices.end(), value.name) != choices.end())
                        throw std::invalid_argument("cannot assign both views of one choice");
                    choices.push_back(value.name);
                    const auto& rule = declared.references[ref->second];
                    if (std::holds_alternative<Null>(value.value) && !rule.indexed->prefix) {
                        if (!selected(slot, rule, {})) {
                            const auto old = unselected(slot, rule, {});
                            if (std::holds_alternative<Null>(old)) continue;
                            if (const auto* literal = std::get_if<std::int64_t>(&old);
                                    literal && (!rule.indexed->bind_ordinal || *literal < rule.indexed->offset)) continue;
                        }
                        normalized.push_back({value.name, rule.indexed->cleared});
                    } else {
                        if (!std::holds_alternative<Record>(value.value) && !std::holds_alternative<UnresolvedReference>(value.value)
                                && !std::holds_alternative<Null>(value.value))
                            throw ReferenceError("a choice reference requires a record, null or unavailable index");
                        normalized.push_back(value);
                    }
                } else normalized.push_back(value);
                continue;
            }
            const auto& property = declared.computed[computed->second];
            if (property.calculation == Calculation::indexed_choice) {
                if (std::find(choices.begin(), choices.end(), property.source) != choices.end())
                    throw std::invalid_argument("cannot assign both views of one choice");
                choices.push_back(property.source);
                normalized.push_back({property.source, choice_code(value.value)});
                continue;
            }
            if (property.calculation == Calculation::selection_property) {
                const auto reference = declared.reference_names.at(property.source);
                auto selection = std::find_if(selection_edits.begin(), selection_edits.end(), [&](const auto& item) { return item.reference == reference; });
                const bool existing = std::any_of(normalized.begin(), normalized.end(), [&](const auto& item) { return item.name == property.source; });
                if (existing && selection == selection_edits.end()) throw std::invalid_argument("cannot assign a reference and its selection properties together");
                if (selection == selection_edits.end()) {
                    selection_edits.push_back({reference, {}, 0}); selection = selection_edits.end() - 1;
                    normalized.push_back({property.source, UnresolvedReference{}});
                }
                if (std::any_of(selection->supplied.begin(), selection->supplied.end(), [&](const auto& item) { return item.name == property.property; }))
                    throw std::invalid_argument("duplicate assignment to one selection property");
                selection->supplied.push_back({property.property, selection_scalar(declared.references[reference], property, value.value)});
                continue;
            }
            if (property.calculation != Calculation::reference_selector) throw std::invalid_argument("computed property is read-only");
            auto found = std::find_if(normalized.begin(), normalized.end(), [&](const auto& item) { return item.name == property.source; });
            if (found != normalized.end() && std::find(selector_edits.begin(), selector_edits.end(), property.source) == selector_edits.end())
                throw std::invalid_argument("cannot assign a reference and its selector together");
            if (found == normalized.end()) {
                auto current = get(slot, property.source);
                if (!std::holds_alternative<UnresolvedReference>(current)) current = UnresolvedReference{};
                normalized.push_back({property.source, std::move(current)});
                selector_edits.push_back(property.source);
                found = normalized.end() - 1;
            }
            auto& selected = std::get<UnresolvedReference>(found->value).selector;
            auto key = std::find_if(selected.begin(), selected.end(), [&](const auto& item) { return item.name == property.property; });
            if (key == selected.end()) selected.push_back({property.property, value.value});
            else key->value = value.value;
        }
        return normalized;
    }
    void edit(std::uint32_t slot, std::span<const NamedValue> values) {
        mutable_operation();
        std::vector<detail::RecordEdit> records;
        // Resolve forwarded fields before normalizing selection aliases. Every
        // meaningful destination is written once, even if several public names
        // could reach it. Nothing is committed by routing or preflight.
        for (const auto& value : values) {
            auto destination = slot;
            std::string_view name = value.name;
            for (;;) {
                const auto& declared = definition(destination);
                const auto found = declared.computed_names.find(name);
                if (found == declared.computed_names.end()) break;
                const auto& property = declared.computed[found->second];
                if (!forwards_property(property.calculation)) break;
                if (property.read_only) throw std::invalid_argument("computed property is read-only");
                destination = property_owner(destination, property);
                if (destination == none) throw ReferenceError("attach the record before editing owner properties");
                name = property.property;
            }
            auto record = std::find_if(records.begin(), records.end(), [&](const auto& item) { return item.slot == destination; });
            if (record == records.end()) {
                records.push_back({destination, {}});
                record = records.end() - 1;
            }
            if (std::any_of(record->values.begin(), record->values.end(), [&](const auto& item) { return item.name == name; }))
                throw std::invalid_argument("duplicate assignment to one model property");
            record->values.push_back({std::string(name), value.value});
        }
        std::vector<std::vector<SelectionEdit>> selections(records.size());
        for (std::size_t index = 0; index != records.size(); ++index) {
            auto& record = records[index];
            record.values = normalize_edit(record.slot, record.values, selections[index]);
            const auto& declared = definition(record.slot);
            const auto& rows = pools[nodes[record.slot].type];
            for (auto& value : record.values) if (!declared.reference_names.contains(value.name)) {
                const auto field = rows.layout().field(value.name);
                if (rows.layout().definition(field).ordinal_on_null)
                    pack_ordinal_value(rows, field, value.value, ordinal(record.slot));
                else
                    rows.normalize(field, value.value);
            }
        }
        resolve_selection_edits(records, selections);
        resolve_choice_edits(records);
        resolve_prefix_edits(records);
        Preview proposed_view;
        proposed_view.related = records;
        for (const auto& record : records)
            for (const auto& value : record.values)
                if (const auto* projection = projection_for(record.slot, value.name); projection
                        && projected(record.slot, *projection, proposed_view))
                    throw std::invalid_argument("calculated field follows its current binding");
        std::vector<Record> dependencies;
        for (const auto& record : records)
            if (const auto dependents = definition(record.slot).projection_dependents) {
                const CallbackScope callback(*this);
                dependents(ValidationView{this, &proposed_view}, Record{shared_from_this(), record.slot}, record.values, dependencies);
            }
        reconcile_projections(records, proposed_view, dependencies);
        proposed_view.related = records;
        check_property_cycles(slot, proposed_view);
        auto prepared = prepare_edit(records, proposed_view);
        apply_edit(prepared);
    }
    struct PoolEdit { std::uint16_t type; std::vector<detail::RowUpdate> rows; };
    struct PreparedEdit { IndexPlan index; std::vector<PoolEdit> pools; };
    PreparedEdit prepare_edit(std::span<detail::RecordEdit> records, Preview proposed_view = {}) {
        proposed_view.related = records;
        std::vector<Change> changes;
        for (auto& record : records) {
            const auto source = record.slot;
            const auto& declared = definition(source);
            const auto& rows = pools[nodes[source].type];
            for (auto& value : record.values) {
                if (const auto found = declared.reference_names.find(value.name); found != declared.reference_names.end()) {
                    const auto& reference = declared.references[found->second];
                    std::optional<detail::TargetId> target;
                    if (const auto* selected = std::get_if<Record>(&value.value)) {
                        (void)check(*selected);
                        target = detail::TargetId{selected->slot_, selected->generation_};
                    } else if (std::holds_alternative<Null>(value.value)) {
                        if (reference.required) throw ReferenceError("required relationship cannot be cleared");
                    } else if (!std::holds_alternative<UnresolvedReference>(value.value)
                            && !(reference.indexed && std::holds_alternative<std::int64_t>(value.value)))
                        throw ReferenceError("reference requires a record, null or unresolved selectors");
                    changes.push_back({{source, found->second}, rows.reference(nodes[source].row, reference.field), target});
                }
                rows.normalize(rows.layout().field(value.name), value.value);
            }
        }
        // All callbacks observe the complete proposal, including writes reached
        // through another record. Incoming edges are projected in the same view.
        for (const auto& record : records) {
            check_property_cycles(record.slot, proposed_view);
            check_record(record.slot, proposed_view);
        }
        for (const auto& change : changes) if (change.after)
            check_link(change.source.source, *change.after,
                       definition(change.source.source).references[change.source.field],
                       proposed_view.moving, proposed_view.parent, proposed_view.kind, &proposed_view);
        for (const auto& change : changes) {
            if (change.before) check_record(change.before->slot, proposed_view);
            if (change.after && change.after != change.before) check_record(change.after->slot, proposed_view);
        }
        bool selection_change = false;
        for (const auto& change : changes) selection_change |= definition(change.source.source).references[change.source.field].selection.has_value();
        bool guarded_change = false;
        for (const auto& record : records) {
            const auto& declared = definition(record.slot);
            if (std::any_of(record.values.begin(), record.values.end(), [&](const auto& item) {
                    return std::find(declared.reference_inputs.begin(), declared.reference_inputs.end(), item.name) != declared.reference_inputs.end();
                })) check_domain_links(record.slot, proposed_view);
            guarded_change |= std::any_of(record.values.begin(), record.values.end(), [&](const auto& item) {
                return std::find(declared.guarded_properties.begin(), declared.guarded_properties.end(), item.name) != declared.guarded_properties.end();
            });
        }
        if (selection_change || guarded_change) check_selections(proposed_view, proposed_view.deleting);
        auto index = index_plan(changes);
        std::vector<PoolEdit> prepared;
        for (const auto& record : records) {
            const auto type = nodes[record.slot].type;
            auto pool = std::find_if(prepared.begin(), prepared.end(), [&](const auto& item) { return item.type == type; });
            if (pool == prepared.end()) { prepared.push_back({type, {}}); pool = prepared.end() - 1; }
            pool->rows.push_back({nodes[record.slot].row, fields(type, record.values)});
        }
        for (auto& pool : prepared) pools[pool.type].prepare_updates(pool.rows);
        return {std::move(index), std::move(prepared)};
    }
    void apply_edit(PreparedEdit& prepared) noexcept {
        // No allocation or rejection is allowed after the first row changes.
        for (auto& pool : prepared.pools) pools[pool.type].commit_updates(pool.rows);
        apply_index(prepared.index);
    }
    void activate_unpublished(std::uint32_t root_slot) {
        auto edits = activated_choices(root_slot);
        for (auto& edit : edits) {
            auto& rows = pools[nodes[edit.slot].type];
            for (auto& value : edit.values) {
                const auto field = rows.layout().field(value.name);
                if (const auto* target = std::get_if<Record>(&value.value))
                    rows.bind_reference(nodes[edit.slot].row, field, {target->slot_, target->generation_});
                else rows.set(nodes[edit.slot].row, field, std::move(value.value));
            }
        }
    }
    std::uint32_t create_node(std::uint16_t type, std::span<const NamedValue> values, bool remapping,
                              std::optional<std::size_t> new_ordinal) {
        if (free_node == none && nodes.size() >= none) throw std::length_error("too many model records");
        if (free_node == none) capacity(nodes, nodes.size() + 1);
        const auto slot = free_node == none ? static_cast<std::uint32_t>(nodes.size()) : free_node;
        auto prepared = fields(type, values, true, remapping);
        if (new_ordinal) pack_ordinal_values(pools[type], prepared, *new_ordinal);
        if (definitions().records[type].has_selections) capacity(selection_sources, selection_sources.size() + 1);
        const auto row = pools[type].append(prepared, slot);
        const auto kind = definitions().name(pools[type].layout().name());
        if (free_node == none) nodes.push_back({1, row, none, none, 0, 0, type, kind});
        else {
            const auto next = nodes[slot].row;
            const auto generation = nodes[slot].generation + 1;
            nodes[slot] = {generation, row, none, none, 0, 0, type, kind};
            free_node = next;
        }
        ++live_count;
        if (definitions().records[type].has_selections) selection_sources.push_back(slot);
        return slot;
    }
    void destroy_one(std::uint32_t slot, bool indexed = true) noexcept {
        auto& node = nodes[slot];
        if (definition(slot).has_selections) {
            const auto found = std::find(selection_sources.begin(), selection_sources.end(), slot);
            if (found != selection_sources.end()) selection_sources.erase(found);
        }
        if (indexed) {
            const auto& references = definition(slot).references;
            for (std::size_t field = 0; field != references.size(); ++field)
                if (const auto target = pools[node.type].reference(node.row, references[field].field)) {
                    const auto found = incoming.find(target->slot);
                    if (found != incoming.end()) {
                        const Address address{slot, static_cast<std::uint16_t>(field)};
                        auto& edges = found->second;
                        const auto edge = std::find(edges.begin(), edges.end(), address);
                        if (edge != edges.end()) edges.erase(edge);
                        if (edges.empty()) incoming.erase(found);
                    }
                }
        }
        if (node.children != none) release_list(node.children);
        if (const auto move = pools[node.type].erase(node.row)) nodes[move->owner].row = move->row;
        if (node.generation == none) node = {0, none, none, none, 0, 0, 0, 0};
        else {
            ++node.generation;
            node.row = free_node;
            node.parent = node.children = none;
            node.handles = 0;
            node.subtree_handles = 0;
            node.ordinal = 0;
            free_node = slot;
        }
        --live_count;
    }
    void collect(std::uint32_t slot) noexcept {
        auto current = slot;
        for (;;) {
            auto& node = nodes[current];
            if (node.children != none && !lists[node.children].slots.empty()) {
                const auto child = lists[node.children].slots.back();
                lists[node.children].slots.pop_back();
                current = child;
            } else {
                const auto parent = node.parent;
                destroy_one(current);
                if (current == slot) break;
                current = parent;
            }
        }
    }
    void retain(std::uint32_t slot) {
        if (nodes[slot].handles == none) throw std::length_error("too many views of one record");
        for (auto parent = slot; parent != none; parent = nodes[parent].parent)
            if (nodes[parent].subtree_handles == none) throw std::length_error("too many views of one ownership tree");
        ++nodes[slot].handles;
        for (auto parent = slot; parent != none; parent = nodes[parent].parent) ++nodes[parent].subtree_handles;
    }
    void release(std::uint32_t slot, std::uint32_t generation) noexcept {
        if (!valid(slot, generation)) return;
        --nodes[slot].handles;
        auto top = slot;
        for (auto parent = slot; parent != none; parent = nodes[parent].parent) {
            --nodes[parent].subtree_handles;
            top = parent;
        }
        if (top != root && top != constructing_root && !nodes[top].subtree_handles) collect(top);
    }

    std::uint32_t build(const RecordInit& initial, bool remapping = false, bool defer_links = false,
                        std::optional<std::size_t> attached_ordinal = {}) {
        mutable_operation();
        // Validate ownership/cardinality and size the rollback/traversal buffers
        // before creating anything. Field validation occurs in each row append.
        std::vector<const RecordInit*> pending{&initial};
        std::size_t population = 0;
        while (!pending.empty()) {
            const auto* item = pending.back(); pending.pop_back();
            const auto type = definitions().type(item->type);
            const auto& declarations = definitions().records[type].children;
            std::vector<std::size_t> counts(declarations.size());
            for (const auto& child : item->children) {
                const auto kind = definitions().name(child.name);
                const auto& declaration = definitions().child(type, kind);
                const auto target = definitions().type(child.record.type);
                if (std::find(declaration.types.begin(), declaration.types.end(), target) == declaration.types.end())
                    throw std::invalid_argument("wrong owned child type");
                ++counts[static_cast<std::size_t>(&declaration - declarations.data())];
                pending.push_back(&child.record);
            }
            for (std::size_t i = 0; i != counts.size(); ++i)
                if (counts[i] < declarations[i].minimum || (declarations[i].maximum && counts[i] > *declarations[i].maximum))
                    throw std::invalid_argument("owned child count is outside its declared bounds");
            if (++population >= none) throw std::length_error("too many initialized records");
        }
        struct Task { const RecordInit* record; std::uint32_t parent; std::uint16_t kind; };
        std::vector<Task> tasks;
        tasks.reserve(population);
        std::vector<std::uint32_t> created;
        created.reserve(population);
        tasks.push_back({&initial, none, 0});
        bool indexed = false;
        const auto previous_construction = constructing_root;
        try {
            while (!tasks.empty()) {
                const auto task = tasks.back(); tasks.pop_back();
                const auto type = definitions().type(task.record->type);
                const auto position = task.parent == none ? 0u : append_ordinal(task.parent, task.kind);
                std::optional<std::size_t> new_ordinal;
                if (!remapping && definitions().records[type].has_ordinal_values)
                    new_ordinal = task.parent == none ? attached_ordinal : std::optional<std::size_t>{position};
                const auto slot = create_node(type, task.record->values, remapping, new_ordinal);
                created.push_back(slot);
                if (task.parent != none) {
                    auto& owned = ensure_children(task.parent, children(task.parent).size() + 1);
                    owned.push_back(slot);
                    nodes[slot].parent = task.parent;
                    nodes[slot].kind = task.kind;
                    nodes[slot].ordinal = position;
                }
                for (auto it = task.record->children.rbegin(); it != task.record->children.rend(); ++it)
                    tasks.push_back({&it->record, slot, definitions().name(it->name)});
            }
            if (remapping || defer_links) return created.front();
            constructing_root = created.front();
            activate_unpublished(created.front());
            for (const auto slot : created) {
                const auto& node = nodes[slot];
                auto& rows = pools[node.type];
                for (const auto& projection : definition(slot).projections) {
                    const auto field = rows.layout().field(projection.name);
                    if (rows.has(node.row, field) && projected(slot, projection)) clear_projected_storage(rows, node.row, field);
                }
            }
            std::vector<Change> links;
            for (const auto slot : created) {
                const auto& declared = definition(slot);
                for (std::size_t i = 0; i != declared.references.size(); ++i)
                    if (const auto target = pools[nodes[slot].type].reference(nodes[slot].row, declared.references[i].field)) {
                        check_link(slot, *target, declared.references[i], none, none, no_kind, nullptr, false);
                        links.push_back({{slot, static_cast<std::uint16_t>(i)}, std::nullopt, target});
                    }
                check_property_cycles(slot);
            }
            auto index = index_plan(links);
            apply_index(index);
            indexed = true;
            for (const auto& link : links) check_link(link.source.source, *link.after, definition(link.source.source).references[link.source.field]);
            for (const auto slot : created) check_record(slot);
            check_selections();
            constructing_root = previous_construction;
        } catch (...) {
            constructing_root = previous_construction;
            for (auto it = created.rbegin(); it != created.rend(); ++it) destroy_one(*it, indexed);
            throw;
        }
        return created.front();
    }

    RecordInit snapshot(std::uint32_t slot) {
        RecordInit initial{std::string(pools[nodes[slot].type].layout().name()), {}, {}};
        struct Task { std::uint32_t slot; RecordInit* output; };
        std::vector<Task> tasks{{slot, &initial}};
        while (!tasks.empty()) {
            const auto task = tasks.back(); tasks.pop_back();
            const auto& rows = pools[nodes[task.slot].type];
            for (std::size_t i = 0; i != rows.layout().size(); ++i) {
                const auto field = rows.layout().field(i);
                const auto& name = rows.layout().definition(field).name;
                if (rows.has(nodes[task.slot].row, field)) {
                    const auto& declared = definition(task.slot);
                    const auto reference = declared.reference_names.find(name);
                    const bool raw_choice = reference != declared.reference_names.end() && declared.references[reference->second].indexed
                        && !rows.reference(nodes[task.slot].row, field);
                    task.output->values.push_back({name, raw_choice || rows.layout().definition(field).ordinal_on_null
                        || projection_for(task.slot, name)
                        ? rows.get(nodes[task.slot].row, field) : get(task.slot, name)});
                }
            }
            task.output->children.reserve(children(task.slot).size());
            for (const auto child : children(task.slot)) {
                const auto& node = nodes[child];
                task.output->children.push_back({definitions().names[node.kind], {std::string(pools[node.type].layout().name()), {}, {}}});
                tasks.push_back({child, &task.output->children.back().record});
            }
        }
        return initial;
    }
    void remap_copy(ModelStore& original, std::uint32_t old_root, std::uint32_t new_root,
                    std::uint32_t destination = none, std::uint16_t kind = no_kind,
                    std::optional<std::size_t> ordinal = {}) {
        std::unordered_map<std::uint32_t, std::uint32_t> mapping;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> pairs{{old_root, new_root}};
        for (std::size_t i = 0; i != pairs.size(); ++i) {
            const auto [old_slot, new_slot] = pairs[i];
            mapping.emplace(old_slot, new_slot);
            const auto& before = original.children(old_slot);
            const auto& after = children(new_slot);
            if (before.size() != after.size()) throw std::logic_error("copied ownership shape changed");
            for (std::size_t j = 0; j != before.size(); ++j) pairs.emplace_back(before[j], after[j]);
        }
        std::vector<Change> changes;
        for (const auto [old_slot, new_slot] : pairs) {
            (void)old_slot;
            const auto& declared = definition(new_slot);
            auto& rows = pools[nodes[new_slot].type];
            for (std::size_t i = 0; i != declared.references.size(); ++i) {
                const auto& reference = declared.references[i];
                const auto selected = rows.reference(nodes[new_slot].row, reference.field);
                if (!selected) continue;
                auto target = *selected;
                if (const auto found = mapping.find(target.slot); found != mapping.end()) {
                    target = {found->second, nodes[found->second].generation};
                    rows.set(nodes[new_slot].row, reference.field, Record{shared_from_this(), target.slot});
                } else if (this != &original) throw ReferenceError("whole-document copy has an external target");
                changes.push_back({{new_slot, static_cast<std::uint16_t>(i)}, std::nullopt, target});
            }
        }
        const Preview view{none, {}, new_root, destination, kind, {}, ordinal};
        auto activated = activated_choices(new_root, view, ChoiceActivation::ordinary);
        for (auto& edit : activated) {
            auto& rows = pools[nodes[edit.slot].type];
            for (auto& value : edit.values) {
                const auto field = rows.layout().field(value.name);
                if (const auto* target = std::get_if<Record>(&value.value)) {
                    const detail::TargetId selected{target->slot_, target->generation_};
                    rows.bind_reference(nodes[edit.slot].row, field, selected);
                    changes.push_back({{edit.slot, definition(edit.slot).reference_names.at(value.name)}, std::nullopt, selected});
                } else rows.set(nodes[edit.slot].row, field, std::move(value.value));
            }
        }
        // Remap every primary target before checking selected-parent chains.
        for (const auto& change : changes) check_link(change.source.source, *change.after,
            definition(change.source.source).references[change.source.field], new_root, destination, kind, &view, false);
        auto index = index_plan(changes);
        apply_index(index);
        for (const auto& change : changes) check_link(change.source.source, *change.after,
            definition(change.source.source).references[change.source.field], new_root, destination, kind, &view);
        for (const auto [old_slot, new_slot] : pairs) {
            check_property_cycles(new_slot);
            if (this == &original) {
                const auto& node = nodes[new_slot];
                auto& rows = pools[node.type];
                for (const auto& projection : definition(new_slot).projections) {
                    const auto field = rows.layout().field(projection.name);
                    if (projected(new_slot, projection, view)) {
                        clear_projected_storage(rows, node.row, field);
                    } else if (auto value = original.projected(old_slot, projection))
                        rows.set(node.row, field, std::move(*value));
                }
            }
            check_record(new_slot, view);
            const auto& before = original.definition(old_slot);
            const auto& after = definition(new_slot);
            for (std::size_t i = 0; i != after.references.size(); ++i) if (after.references[i].selection
                    && !selected(new_slot, after.references[i], view)
                    && std::holds_alternative<UnresolvedReference>(unselected(new_slot, after.references[i], view))) {
                const auto old_scope = original.lookup_scope(old_slot, before.references[i]).owner;
                const auto found = mapping.find(old_scope);
                if (found == mapping.end() && this != &original) throw ReferenceError("copied selection has an external lookup scope");
                const auto expected = found == mapping.end() ? old_scope : found->second;
                if (lookup_scope(new_slot, after.references[i], view).owner != expected)
                    throw ReferenceError("copied unavailable selection changes lookup scope");
            }
        }
    }
    Record copy(std::uint32_t source, std::optional<std::uint32_t> parent,
                std::string_view kind, std::optional<std::size_t> ordinal) {
        const auto original_kind = nodes[source].kind;
        const auto initial = snapshot(source);
        const auto copied = build(initial, true);
        Record result{shared_from_this(), copied};
        nodes[copied].kind = parent ? definitions().name(kind) : original_kind;
        remap_copy(*this, source, copied, parent.value_or(none), nodes[copied].kind, ordinal);
        if (parent) move(copied, *parent, kind, ordinal, true);
        return result;
    }

    Record add(std::uint32_t parent, std::string_view kind, const RecordInit& initial,
               std::optional<std::size_t> ordinal) {
        const auto type = definitions().type(initial.type);
        auto attached_ordinal = ordinal;
        if (definitions().records[type].has_ordinal_values && !attached_ordinal)
            attached_ordinal = append_ordinal(parent, definitions().name(kind));
        const auto added = build(initial, false, true, attached_ordinal);
        Record result{shared_from_this(), added};
        // Register only live targets of this provisional tree. The owning
        // handle removes the rows and any registered edges if preflight fails.
        std::vector<Change> links;
        std::vector<std::uint32_t> pending{added};
        while (!pending.empty()) {
            const auto slot = pending.back();
            pending.pop_back();
            const auto& node = nodes[slot];
            const auto& references = definition(slot).references;
            for (std::size_t index = 0; index < references.size(); ++index) {
                if (const auto target = pools[node.type].reference(node.row, references[index].field))
                    links.push_back({{slot, static_cast<std::uint16_t>(index)}, std::nullopt, target});
            }
            const auto& owned = children(slot);
            pending.insert(pending.end(), owned.begin(), owned.end());
        }
        auto index = index_plan(links);
        apply_index(index);
        move(added, parent, kind, ordinal, true);
        return result;
    }

    void check_removal(std::uint32_t slot) const {
        const auto& node = nodes[slot];
        if (slot == root) throw std::invalid_argument("document root cannot be detached or erased");
        if (node.parent == none) return;
        const auto& rule = definitions().child(nodes[node.parent].type, node.kind);
        if (rule.minimum && count(node.parent, node.kind) <= rule.minimum)
            throw std::invalid_argument("removing this child violates the minimum count");
    }
    bool within(std::uint32_t slot, std::uint32_t ancestor) const noexcept {
        for (; slot != none; slot = nodes[slot].parent) if (slot == ancestor) return true;
        return false;
    }
    void check_domain_links(std::uint32_t root_slot, const Preview& view) {
        std::vector<std::uint32_t> pending{root_slot};
        while (!pending.empty()) {
            const auto slot = pending.back(); pending.pop_back();
            const auto& declared = definition(slot);
            if (slot != root_slot && declared.validate) check_record(slot, view);
            for (const auto& rule : declared.references) if (const auto target = selected(slot, rule, view))
                check_link(slot, *target, rule, view.moving, view.parent, view.kind, &view);
            if (const auto found = incoming.find(slot); found != incoming.end())
                for (const auto edge : found->second) {
                    const auto& rule = definition(edge.source).references[edge.field];
                    // A batch may already have moved this incoming relationship.
                    if (selected(edge.source, rule, view) == detail::TargetId{slot, nodes[slot].generation})
                        check_link(edge.source, {slot, nodes[slot].generation}, rule, view.moving, view.parent, view.kind, &view);
                }
            for (const auto child : children(slot)) pending.push_back(child);
        }
    }
    void check_links_after_move(std::uint32_t slot, std::uint32_t parent, bool deleting = false,
                                std::uint16_t kind = no_kind, bool copied_attachment = false,
                                std::optional<std::size_t> ordinal = {}, const Preview* proposal = nullptr,
                                bool check_selection_scopes = true) {
        const auto view = proposal ? *proposal : Preview{none, {}, slot, parent, kind, {}, ordinal, deleting};
        if (check_selection_scopes) check_selections(view, deleting, copied_attachment);
        std::vector<std::uint32_t> pending{slot};
        while (!pending.empty()) {
            const auto item = pending.back(); pending.pop_back();
            // A descendant can have contextual rules without a resolved edge,
            // for example an unavailable dimension selection. Moving its
            // collection still changes that descendant's namespace.
            if (!deleting && item != slot) check_record(item, view);
            if (!deleting) check_property_cycles(item, view);
            const auto& references = definition(item).references;
            for (const auto& reference : references) if (const auto target = selected(item, reference, view)) {
                if (!deleting) {
                    check_link(item, *target, reference, slot, parent, kind, &view);
                } else if (definition(target->slot).validate && !within(target->slot, slot)) {
                    // A retained target's rules may depend on incoming edges.
                    check_record(target->slot, view);
                }
            }
            if (const auto found = incoming.find(item); found != incoming.end()) {
                for (const auto& edge : found->second) {
                    if (within(edge.source, slot)) continue;
                    if (deleting) throw ReferenceError("record is used by a reference outside the deleted subtree");
                    check_link(edge.source, {item, nodes[item].generation}, definition(edge.source).references[edge.field], slot, parent, kind, &view);
                }
            }
            for (const auto child : children(item)) pending.push_back(child);
        }
    }
    void erase(const Record& record, bool check_selection_scopes = true) {
        (void)check(record);
        const auto slot = record.slot_;
        mutable_operation();
        check_removal(slot);
        Preview view{none, {}, slot};
        view.deleting = true;
        std::vector<detail::RecordEdit> choices;
        append_prefix_sibling_choices(view, choices);
        view.related = choices;
        check_links_after_move(slot, none, true, no_kind, false, {}, &view, check_selection_scopes);
        if (nodes[slot].parent != none) check_record(nodes[slot].parent, view);
        auto prepared = prepare_edit(choices, view);
        apply_edit(prepared);
        unlink(slot);
        collect(slot);
    }
    void remove_child_slot(std::uint32_t slot) noexcept {
        const auto& node = nodes[slot];
        auto& siblings = lists[nodes[node.parent].children].slots;
        const auto position = definition(node.parent).children.size() == 1
            ? siblings.begin() + static_cast<std::ptrdiff_t>(node.ordinal) : std::find(siblings.begin(), siblings.end(), slot);
        for (auto it = siblings.erase(position); it != siblings.end(); ++it)
            if (nodes[*it].kind == node.kind) --nodes[*it].ordinal;
    }
    void unlink(std::uint32_t slot) noexcept {
        auto& node = nodes[slot];
        if (node.parent == none) return;
        auto top = node.parent;
        for (auto parent = node.parent; parent != none; parent = nodes[parent].parent) {
            nodes[parent].subtree_handles -= node.subtree_handles;
            top = parent;
        }
        const auto list = nodes[node.parent].children;
        remove_child_slot(slot);
        if (lists[list].slots.empty()) { release_list(list); nodes[node.parent].children = none; }
        node.parent = none;
        node.ordinal = 0;
        ++ownership_revision;
        if (top != root && !nodes[top].subtree_handles) collect(top);
    }
    void move(std::uint32_t slot, std::uint32_t parent, std::string_view name,
              std::optional<std::size_t> ordinal, bool copied_attachment = false) {
        mutable_operation();
        if (slot == root) throw std::invalid_argument("document root cannot be moved");
        for (auto ancestor = parent; ancestor != none; ancestor = nodes[ancestor].parent)
            if (ancestor == slot) throw std::invalid_argument("ownership cycle");
        const auto kind = definitions().name(name);
        const auto& rule = definitions().child(nodes[parent].type, kind);
        if (std::find(rule.types.begin(), rule.types.end(), nodes[slot].type) == rule.types.end())
            throw std::invalid_argument("wrong owned child type");
        const bool same_family = nodes[slot].parent == parent && nodes[slot].kind == kind;
        if (!same_family) {
            check_removal(slot);
            if (rule.maximum && count(parent, kind) >= *rule.maximum) throw std::invalid_argument("maximum child count exceeded");
        }
        Preview view{none, {}, slot, parent, kind, {}, ordinal};
        auto choices = activated_choices(slot, view, ChoiceActivation::newly_active);
        append_prefix_sibling_choices(view, choices);
        view.related = choices;
        prepare_moved_projections(slot, view, choices);
        check_links_after_move(slot, parent, false, kind, copied_attachment, ordinal, &view);
        check_record(slot, view);
        check_record(parent, view);
        if (nodes[slot].parent != none && nodes[slot].parent != parent) check_record(nodes[slot].parent, view);
        auto prepared = prepare_edit(choices, view);
        const bool same_parent = nodes[slot].parent == parent;
        for (auto ancestor = parent; ancestor != none; ancestor = nodes[ancestor].parent) {
            bool already_counted = false;
            for (auto old = nodes[slot].parent; old != none; old = nodes[old].parent)
                if (old == ancestor) { already_counted = true; break; }
            if (!already_counted && nodes[ancestor].subtree_handles > none - nodes[slot].subtree_handles)
                throw std::length_error("too many views after reparenting");
        }
        const auto& owned = children(parent);
        const auto last = count(parent, kind, slot);
        const auto position = ordinal.value_or(last);
        if (position > last) throw std::out_of_range("child ordinal is out of range");
        auto insertion = owned.size() - same_parent;
        if (position != last) {
            insertion = position;
            if (definition(parent).children.size() != 1) {
                std::size_t matches = 0;
                insertion = 0;
                for (const auto child : owned) {
                    if (same_parent && child == slot) continue;
                    if (nodes[child].kind == kind && matches++ == position) break;
                    ++insertion;
                }
            }
        }
        // All rejection and allocation precedes unlinking the original parent.
        ensure_children(parent, children(parent).size() + (same_parent ? 0 : 1));
        apply_edit(prepared);
        if (same_parent) remove_child_slot(slot);
        else unlink(slot);
        auto& target = lists[nodes[parent].children].slots;
        const auto added = target.insert(target.begin() + static_cast<std::ptrdiff_t>(insertion), slot);
        nodes[slot].parent = parent;
        nodes[slot].kind = kind;
        nodes[slot].ordinal = static_cast<std::uint32_t>(position);
        for (auto it = added + 1; it != target.end(); ++it)
            if (nodes[*it].kind == kind) ++nodes[*it].ordinal;
        if (!same_parent)
            for (auto ancestor = parent; ancestor != none; ancestor = nodes[ancestor].parent)
                nodes[ancestor].subtree_handles += nodes[slot].subtree_handles;
        ++ownership_revision;
    }
};

bool ValidationView::has(const Record& record, std::string_view name) const {
    const auto& node = store_->check(record);
    const auto& declared = store_->definition(record.slot_);
    if (const auto found = declared.computed_names.find(name); found != declared.computed_names.end()) {
        const auto& property = declared.computed[found->second];
        if (property.calculation != Calculation::indexed_choice)
            throw std::invalid_argument("validation reads stored inputs, not calculated properties");
        const auto& rule = declared.references.at(declared.reference_names.at(property.source));
        return store_->selected(record.slot_, rule, *preview_).has_value()
            || !std::holds_alternative<Null>(store_->unselected(record.slot_, rule, *preview_));
    }
    if (const auto ref = declared.reference_names.find(name); ref != declared.reference_names.end() && declared.references[ref->second].indexed) return true;
    if (record.slot_ == preview_->edited && preview_->removed == name) return false;
    if (store_->proposed(record.slot_, name, *preview_)) return true;
    const auto& rows = store_->pools[node.type];
    try { return rows.has(node.row, rows.layout().field(name)); }
    catch (const std::out_of_range&) { return false; }
}
Value ValidationView::get(const Record& record, std::string_view name) const {
    const auto& node = store_->check(record);
    const auto& declared = store_->definition(record.slot_);
    if (const auto found = declared.computed_names.find(name); found != declared.computed_names.end()) {
        const auto& property = declared.computed[found->second];
        if (property.calculation != Calculation::indexed_choice)
            throw std::invalid_argument("validation reads stored inputs, not calculated properties");
        const auto& rule = declared.references.at(declared.reference_names.at(property.source));
        if (const auto target = store_->selected(record.slot_, rule, *preview_))
            return ModelStore::offset(store_->projected_ordinal(target->slot, *preview_), property.offset);
        const auto value = store_->unselected(record.slot_, rule, *preview_);
        if (std::holds_alternative<std::int64_t>(value)) return value;
        if (const auto* missing = std::get_if<UnresolvedReference>(&value))
            for (const auto& field : missing->selector)
                if (field.name == property.property) return field.value;
        return property.fallback;
    }
    if (const auto ref = declared.reference_names.find(name); ref != declared.reference_names.end() && declared.references[ref->second].indexed) {
        const auto& rule = declared.references[ref->second];
        if (const auto target = store_->selected(record.slot_, rule, *preview_)) return Record{store_->shared_from_this(), target->slot};
        const auto current = store_->unselected(record.slot_, rule, *preview_);
        return std::holds_alternative<std::int64_t>(current) ? Value{Null{}} : current;
    }
    if (record.slot_ == preview_->edited && preview_->removed == name) throw std::out_of_range("proposed property is absent");
    if (const auto* value = store_->proposed(record.slot_, name, *preview_)) {
        if (std::holds_alternative<Null>(*value) && store_->field_definition(node.type, name).ordinal_on_null)
            return ModelStore::offset(store_->projected_ordinal(record.slot_, *preview_), 0);
        return *value;
    }
    if (const auto found = declared.reference_names.find(name); found != declared.reference_names.end()) {
        const auto& rule = declared.references[found->second];
        if (const auto target = store_->selected(record.slot_, rule, *preview_)) return Record{store_->shared_from_this(), target->slot};
    }
    const auto& rows = store_->pools[node.type];
    const auto field = rows.layout().field(name);
    auto value = rows.get(node.row, field);
    if (std::holds_alternative<Null>(value) && rows.layout().definition(field).ordinal_on_null)
        return ModelStore::offset(store_->projected_ordinal(record.slot_, *preview_), 0);
    return value;
}
double ValidationView::number(const Record& record, std::string_view name) const {
    const auto value = get(record, name);
    if (const auto* real = std::get_if<double>(&value)) return *real;
    if (const auto* integer = std::get_if<std::int64_t>(&value)) return static_cast<double>(*integer);
    throw std::invalid_argument("validation property is not numeric");
}
std::int64_t ValidationView::integer(const Record& record, std::string_view name) const {
    const auto value = get(record, name);
    if (const auto* integer = std::get_if<std::int64_t>(&value)) return *integer;
    throw std::invalid_argument("validation property is not an integer");
}
bool ValidationView::boolean(const Record& record, std::string_view name) const {
    const auto value = get(record, name);
    if (const auto* flag = std::get_if<bool>(&value)) return *flag;
    throw std::invalid_argument("validation property is not boolean");
}
std::optional<Record> ValidationView::target(const Record& record, std::string_view name) const {
    auto value = get(record, name);
    if (const auto* target = std::get_if<Record>(&value)) return *target;
    if (std::holds_alternative<Null>(value)) return {};
    if (std::holds_alternative<UnresolvedReference>(value)) throw ReferenceError("validation relationship is unresolved");
    throw std::invalid_argument("validation property is not a relationship");
}
std::optional<Record> ValidationView::parent(const Record& record) const {
    const auto& node = store_->check(record);
    const auto parent = record.slot_ == preview_->moving ? preview_->parent : node.parent;
    return parent == none ? std::optional<Record>{} : Record{store_->shared_from_this(), parent};
}
std::string_view ValidationView::kind(const Record& record) const {
    const auto& node = store_->check(record);
    const auto kind = record.slot_ == preview_->moving && preview_->kind != no_kind ? preview_->kind : node.kind;
    return store_->definitions().names[kind];
}
std::vector<Record> ValidationView::children(const Record& record, std::string_view kind_name) const {
    (void)store_->check(record);
    std::vector<std::uint32_t> slots;
    slots.reserve(store_->children(record.slot_).size() + 1);
    for (const auto child : store_->children(record.slot_)) if (child != preview_->moving) slots.push_back(child);
    if (preview_->moving != none && preview_->parent == record.slot_) {
        const auto kind = preview_->kind == no_kind ? store_->nodes[preview_->moving].kind : preview_->kind;
        auto position = slots.size();
        std::size_t matches = 0;
        for (std::size_t i = 0; i != slots.size(); ++i) if (store_->nodes[slots[i]].kind == kind) {
            if (preview_->ordinal && matches == *preview_->ordinal) { position = i; break; }
            ++matches;
        }
        if (preview_->ordinal && position == slots.size() && matches != *preview_->ordinal) throw std::out_of_range("proposed child ordinal is out of range");
        slots.insert(slots.begin() + static_cast<std::ptrdiff_t>(position), preview_->moving);
    }
    std::vector<Record> result;
    const auto wanted = store_->definitions().name(kind_name);
    result.reserve(slots.size());
    for (const auto child : slots) {
        const auto kind = child == preview_->moving && preview_->kind != no_kind ? preview_->kind : store_->nodes[child].kind;
        if (kind_name.empty() || kind == wanted) result.push_back(Record{store_->shared_from_this(), child});
    }
    return result;
}
std::vector<ReferenceUse> ValidationView::incoming(const Record& record) const {
    (void)store_->check(record);
    std::vector<ReferenceUse> result;
    if (const auto found = store_->incoming.find(record.slot_); found != store_->incoming.end())
        for (const auto edge : found->second) {
            if (preview_->deleting && store_->within(edge.source, preview_->moving)) continue;
            const auto& rule = store_->definition(edge.source).references[edge.field];
            if (store_->selected(edge.source, rule, *preview_) == detail::TargetId{record.slot_, record.generation_})
                result.push_back({Record{store_->shared_from_this(), edge.source}, rule.name});
        }
    const auto append = [&](std::uint32_t source, std::span<const NamedValue> values) {
        const auto& declared = store_->definition(source);
        for (const auto& value : values) {
            const auto found = declared.reference_names.find(value.name);
            if (found == declared.reference_names.end()) continue;
            const auto& rule = declared.references[found->second];
            const auto before = store_->pools[store_->nodes[source].type].reference(store_->nodes[source].row, rule.field);
            const auto after = store_->selected(source, rule, *preview_);
            if (after != before && after == detail::TargetId{record.slot_, record.generation_})
                result.push_back({Record{store_->shared_from_this(), source}, rule.name});
        }
    };
    if (preview_->edited != none) append(preview_->edited, preview_->values);
    for (const auto& edit : preview_->related) append(edit.slot, edit.values);
    return result;
}

Record::Record(std::shared_ptr<ModelStore> store, std::uint32_t slot) : store_(std::move(store)), slot_(slot), generation_(store_->nodes[slot].generation) {
    store_->retain(slot);
}
Record::~Record() { if (store_) store_->release(slot_, generation_); }
Record::Record(const Record& other) : store_(other.store_), slot_(other.slot_), generation_(other.generation_) {
    if (valid()) store_->retain(slot_);
}
Record& Record::operator=(const Record& other) { if (this != &other) { Record copy(other); *this = std::move(copy); } return *this; }
Record::Record(Record&& other) noexcept : store_(std::move(other.store_)), slot_(other.slot_), generation_(other.generation_) {}
Record& Record::operator=(Record&& other) noexcept {
    if (this != &other) {
        if (store_) store_->release(slot_, generation_);
        store_ = std::move(other.store_); slot_ = other.slot_; generation_ = other.generation_;
    }
    return *this;
}
bool Record::valid() const noexcept { return store_ && store_->valid(slot_, generation_); }
namespace {
ModelStore& store(const std::shared_ptr<ModelStore>& value) {
    if (!value) throw std::out_of_range("record has no store");
    return *value;
}
}
std::string_view Record::type() const { const auto& node = store(store_).check(*this); return store_->pools[node.type].layout().name(); }
std::string_view Record::kind() const { const auto& node = store(store_).check(*this); return store_->definitions().names[node.kind]; }
std::optional<Record> Record::parent() const {
    const auto& node = store(store_).check(*this);
    return node.parent == none ? std::nullopt : std::optional<Record>{Record{store_, node.parent}};
}
std::size_t Record::ordinal() const {
    (void)store(store_).check(*this);
    return store_->ordinal(slot_);
}
std::string Record::path() const {
    (void)store(store_).check(*this);
    return store_->path(slot_);
}
RecordWalk Record::walk(bool include_self) const {
    (void)store(store_).check(*this);
    return RecordWalk{*this, include_self};
}
RecordWalk::RecordWalk(const Record& start, bool include_self)
    : start_(start), frames_{{start.slot_, 0}}, ownership_revision_(start.store_->ownership_revision),
      include_self_(include_self) {}
std::optional<Record> RecordWalk::next() {
    if (frames_.empty()) return std::nullopt;
    if (!start_.valid() || start_.store_->ownership_revision != ownership_revision_)
        throw std::logic_error("a structural edit invalidated this record walk");
    if (include_self_) {
        auto result = start_;
        include_self_ = false;
        return result;
    }
    auto& owner = *start_.store_;
    while (!frames_.empty()) {
        const auto depth = frames_.size() - 1;
        const auto [parent, index] = frames_.back();
        const auto& owned = owner.children(parent);
        if (index == owned.size()) {
            frames_.pop_back();
            continue;
        }
        const auto child = owned[index];
        Record result{start_.store_, child};
        if (!owner.children(child).empty()) frames_.push_back({child, 0});
        ++frames_[depth].next_child;
        return result;
    }
    start_ = {};
    return std::nullopt;
}
std::vector<std::string_view> Record::field_names(bool include_absent) const {
    const auto& node = store(store_).check(*this);
    const auto& declared = store_->definition(slot_);
    const auto& rows = store_->pools[node.type];
    const auto& layout = rows.layout();
    std::vector<std::string_view> result;
    result.reserve(layout.size() + declared.computed.size());
    for (std::size_t i = 0; i < layout.size(); ++i) {
        const auto field = layout.field(i);
        if (include_absent || layout.definition(field).kind == FieldKind::integer_or_reference || rows.has(node.row, field)
                || (store_->projection_for(slot_, layout.definition(field).name) && has(layout.definition(field).name)))
            result.push_back(layout.definition(field).name);
    }
    for (const auto& field : declared.computed)
        if (include_absent || has(field.name)) result.push_back(field.name);
    return result;
}
bool Record::has(std::string_view name) const {
    const auto& node = store(store_).check(*this);
    const auto& declared = store_->definition(slot_);
    if (const auto computed = declared.computed_names.find(name); computed != declared.computed_names.end()) {
        const auto& property = declared.computed[computed->second];
        if (property.calculation == Calculation::indexed_choice)
            return store_->pools[node.type].has(node.row, declared.references.at(declared.reference_names.at(property.source)).field);
        if (forwards_property(property.calculation)) {
            const auto owner = store_->property_owner(slot_, property);
            return owner == none || Record{store_, owner}.has(property.property);
        }
        if (declared.computed[computed->second].calculation != Calculation::reference_selector) return true;
        try { (void)store_->get(slot_, name); return true; }
        catch (const std::out_of_range&) { return false; }
    }
    const auto& rows = store_->pools[node.type];
    if (const auto ref = declared.reference_names.find(name); ref != declared.reference_names.end() && declared.references[ref->second].indexed) return true;
    try {
        if (rows.has(node.row, rows.layout().field(name))) return true;
        if (const auto* projection = store_->projection_for(slot_, name)) return store_->projected(slot_, *projection).has_value();
        return false;
    }
    catch (const std::out_of_range&) { return false; }
}
const FieldDefinition* Record::field_definition(std::string_view name) const {
    const auto& node = store(store_).check(*this);
    const auto& definition = store_->definition(slot_);
    if (definition.reference_names.contains(name)) return nullptr;
    try { return &store_->field_definition(node.type, name); }
    catch (const std::out_of_range&) { return nullptr; }
    catch (const std::invalid_argument&) { return nullptr; }
}
Value Record::get(std::string_view name) const {
    (void)store(store_).check(*this);
    return store_->get(slot_, name);
}
bool Record::follows_ordinal(std::string_view name) const {
    const auto& node = store(store_).check(*this);
    const auto& rows = store_->pools[node.type];
    const auto field = rows.layout().field(name);
    return rows.layout().definition(field).ordinal_on_null && std::holds_alternative<Null>(rows.get(node.row, field));
}
Value Record::get(std::string_view name, Value fallback) const { return has(name) ? get(name) : std::move(fallback); }
double Record::number(std::string_view name) const {
    const auto value = get(name);
    if (const auto* number = std::get_if<double>(&value)) return *number;
    if (const auto* integer = std::get_if<std::int64_t>(&value)) return static_cast<double>(*integer);
    throw std::invalid_argument("field requires a numeric getter");
}
std::int64_t Record::integer(std::string_view name) const {
    const auto value = get(name);
    if (const auto* integer = std::get_if<std::int64_t>(&value)) return *integer;
    throw std::invalid_argument("field is not an integer: " + std::string(name) + " on " + std::string(type()));
}
bool Record::boolean(std::string_view name) const {
    const auto value = get(name);
    if (const auto* boolean = std::get_if<bool>(&value)) return *boolean;
    throw std::invalid_argument("field is not a boolean");
}
std::u16string Record::text(std::string_view name) const {
    auto value = get(name);
    if (auto* text = std::get_if<std::u16string>(&value)) return std::move(*text);
    throw std::invalid_argument("field is not text");
}
Value Record::member(std::string_view name, std::size_t index) const {
    const auto& node = store(store_).check(*this);
    if (!store_->definition(slot_).computed_names.contains(name)) {
        const auto& rows = store_->pools[node.type];
        return rows.member(node.row, rows.layout().field(name), index);
    }
    const auto value = get(name);
    const auto* tuple = std::get_if<Tuple>(&value);
    if (!tuple) throw std::invalid_argument("field is not a tuple");
    if (index >= tuple->size()) throw std::out_of_range("tuple member is out of range");
    return (*tuple)[index];
}
Value Record::member(std::string_view field, std::string_view name) const {
    const auto& node = store(store_).check(*this);
    const auto& spec = store_->field_definition(node.type, field);
    for (std::size_t i = 0; i != spec.members.size(); ++i) if (spec.members[i].name == name) return member(field, i);
    throw std::out_of_range("named tuple member not found");
}
void Record::set_member(std::string_view field, std::size_t index, Value value) {
    auto current = get(field);
    auto* tuple = std::get_if<Tuple>(&current);
    if (!tuple) throw std::invalid_argument("field is not a tuple");
    if (index >= tuple->size()) throw std::out_of_range("tuple member is out of range");
    (*tuple)[index] = std::move(value);
    set(field, std::move(current));
}
void Record::set_member(std::string_view field, std::string_view name, Value value) {
    const auto& node = store(store_).check(*this);
    const auto& spec = store_->field_definition(node.type, field);
    for (std::size_t i = 0; i != spec.members.size(); ++i) if (spec.members[i].name == name) { set_member(field, i, std::move(value)); return; }
    throw std::out_of_range("named tuple member not found");
}
void Record::set(std::string_view name, Value value) {
    const NamedValue field{std::string(name), std::move(value)};
    update(std::span{&field, 1});
}
void Record::update(std::span<const NamedValue> values) {
    (void)store(store_).check(*this);
    store_->edit(slot_, values);
}
void Record::update(std::initializer_list<NamedValue> values) { update(std::span{values.begin(), values.size()}); }
void Record::remove(std::string_view name) {
    const auto& node = store(store_).check(*this);
    store_->mutable_operation();
    const auto& declared = store_->definition(slot_);
    if (const auto* projection = store_->projection_for(slot_, name); projection && store_->projected(slot_, *projection))
        throw std::invalid_argument("calculated field follows its current binding");
    if (declared.reference_names.contains(name)) { set(name, Null{}); return; }
    if (const auto computed = declared.computed_names.find(name); computed != declared.computed_names.end()) {
        const auto& property = declared.computed[computed->second];
        if (property.calculation == Calculation::indexed_choice) {
            const auto& rule = declared.references.at(declared.reference_names.at(property.source));
            auto& rows = store_->pools[node.type];
            if (!rule.indexed->optional) throw std::invalid_argument("required choice cannot be removed");
            if (!rows.has(node.row, rule.field)) throw std::out_of_range("choice is absent");
            const Preview view{slot_, {}, none, none, no_kind, rule.name};
            store_->check_record(slot_, view);
            store_->check_domain_links(slot_, view);
            store_->check_selections(view);
            const auto previous = rows.reference(node.row, rule.field);
            if (previous) store_->check_record(previous->slot, view);
            const ModelStore::Change change{{slot_, declared.reference_names.at(property.source)}, previous, std::nullopt};
            auto index = store_->index_plan(std::span{&change, 1});
            rows.remove(node.row, rule.field);
            store_->apply_index(index);
            return;
        }
        if (forwards_property(property.calculation)) {
            if (property.read_only) throw std::invalid_argument("computed property is read-only");
            const auto owner = store_->property_owner(slot_, property);
            if (owner == none) throw ReferenceError("attach the record before editing owner properties");
            Record{store_, owner}.remove(property.property);
            return;
        }
        if (property.calculation != Calculation::reference_selector) throw std::invalid_argument("computed property is read-only");
        auto current = get(property.source);
        auto* unresolved = std::get_if<UnresolvedReference>(&current);
        if (!unresolved) throw std::out_of_range("unresolved selector is absent");
        auto& selectors = unresolved->selector;
        const auto item = std::find_if(selectors.begin(), selectors.end(), [&](const auto& field) { return field.name == property.property; });
        if (item == selectors.end()) throw std::out_of_range("unresolved selector is absent");
        selectors.erase(item);
        if (selectors.empty()) set(property.source, Null{});
        else set(property.source, std::move(current));
        return;
    }
    auto& rows = store_->pools[node.type];
    const auto field = rows.layout().field(name);
    if (rows.layout().definition(field).required) throw std::invalid_argument("required record field cannot be removed");
    if (!rows.has(node.row, field)) throw std::out_of_range("record field is absent");
    const Preview view{slot_, {}, none, none, no_kind, name};
    store_->check_record(slot_, view);
    if (std::find(declared.reference_inputs.begin(), declared.reference_inputs.end(), name) != declared.reference_inputs.end())
        store_->check_domain_links(slot_, view);
    if (std::find(declared.guarded_properties.begin(), declared.guarded_properties.end(), name) != declared.guarded_properties.end())
        store_->check_selections(view);
    rows.remove(node.row, field);
}
std::optional<Record> Record::target(std::string_view name) const {
    auto value = get(name);
    if (std::holds_alternative<Null>(value)) return std::nullopt;
    if (auto* selected = std::get_if<Record>(&value)) return std::move(*selected);
    if (std::holds_alternative<UnresolvedReference>(value))
        throw ReferenceError("reference target is unresolved at " + path() + " (" + std::string(name) + ")");
    throw std::invalid_argument("field is not a reference");
}
std::vector<ReferenceUse> Record::incoming() const {
    (void)store(store_).check(*this);
    std::vector<ReferenceUse> result;
    const auto found = store_->incoming.find(slot_);
    if (found == store_->incoming.end()) return result;
    result.reserve(found->second.size());
    for (const auto& edge : found->second)
        result.push_back({Record{store_, edge.source}, store_->definition(edge.source).references[edge.field].name});
    return result;
}
std::size_t Record::child_count(std::string_view name) const {
    (void)store(store_).check(*this);
    return name.empty() ? store_->children(slot_).size() : store_->count(slot_, store_->definitions().name(name));
}
Record Record::child(std::string_view name, std::size_t ordinal) const {
    (void)store(store_).check(*this);
    const auto kind = store_->definitions().name(name);
    for (const auto slot : store_->children(slot_)) if (name.empty() || store_->nodes[slot].kind == kind) {
        if (ordinal == 0) return Record{store_, slot};
        --ordinal;
    }
    throw std::out_of_range("owned child not found");
}
std::vector<Record> Record::children(std::string_view name) const {
    (void)store(store_).check(*this);
    std::vector<Record> result;
    result.reserve(child_count(name));
    const auto kind = store_->definitions().name(name);
    for (const auto slot : store_->children(slot_))
        if (name.empty() || store_->nodes[slot].kind == kind) result.push_back(Record{store_, slot});
    return result;
}
void Record::append(std::string_view kind, const Record& child) {
    (void)store(store_).check(*this); (void)store_->check(child);
    store_->move(child.slot_, slot_, kind, std::nullopt);
}
Record Record::add(std::string_view kind, const RecordInit& child, std::optional<std::size_t> ordinal) {
    (void)store(store_).check(*this);
    return store_->add(slot_, kind, child, ordinal);
}
void Record::move_to(const Record& parent, std::string_view kind, std::optional<std::size_t> ordinal) {
    (void)store(store_).check(*this); (void)store_->check(parent);
    store_->move(slot_, parent.slot_, kind, ordinal);
}
void Record::detach() {
    (void)store(store_).check(*this); store_->mutable_operation(); store_->check_removal(slot_);
    Preview view{none, {}, slot_};
    std::vector<detail::RecordEdit> choices;
    store_->append_prefix_sibling_choices(view, choices);
    view.related = choices;
    store_->prepare_moved_projections(slot_, view, choices);
    store_->check_links_after_move(slot_, none, false, no_kind, false, {}, &view);
    if (store_->nodes[slot_].parent != none) store_->check_record(store_->nodes[slot_].parent, view);
    auto prepared = store_->prepare_edit(choices, view);
    store_->apply_edit(prepared);
    store_->unlink(slot_);
}
void detail::LeafDetach::apply(std::span<const Record> leaves) {
    if (leaves.empty()) return;
    auto& owner = store(leaves.front().store_);
    owner.mutable_operation();
    std::vector<std::uint32_t> ordered;
    ordered.reserve(leaves.size());
    for (const auto& leaf : leaves) {
        const auto& node = owner.check(leaf);
        if (node.parent == none || node.children != none || !owner.definition(leaf.slot_).references.empty()
                || owner.incoming.contains(leaf.slot_) || !owner.within(node.parent, owner.root))
            throw std::logic_error("batch detachment requires attached, unlinked leaves");
        const auto& children = owner.definition(node.parent).children;
        if (children.size() != 1 || children.front().minimum != 0)
            throw std::logic_error("batch detachment requires a homogeneous collection with no minimum");
        ordered.push_back(leaf.slot_);
    }
    std::ranges::sort(ordered, {}, [&](auto slot) {
        const auto& node = owner.nodes[slot];
        return std::pair{node.parent, node.ordinal};
    });
    if (std::adjacent_find(ordered.begin(), ordered.end()) != ordered.end())
        throw std::logic_error("batch detachment requires distinct leaves");

    std::size_t next = 0;
    while (next < ordered.size()) {
        const auto& first = owner.nodes[ordered[next]];
        const auto parent = first.parent;
        const auto list = owner.nodes[parent].children;
        auto& siblings = owner.lists[list].slots;
        auto kept = first.ordinal;
        std::uint32_t handles = 0;
        for (std::size_t i = kept; i < siblings.size(); ++i) {
            const auto slot = siblings[i];
            auto& row = owner.nodes[slot];
            if (next < ordered.size() && slot == ordered[next]) {
                handles += row.subtree_handles;
                row.parent = none;
                row.ordinal = 0;
                ++next;
            } else {
                row.ordinal = kept;
                siblings[kept++] = slot;
            }
        }
        siblings.resize(kept);
        if (siblings.empty()) {
            owner.release_list(list);
            owner.nodes[parent].children = none;
        }
        for (auto ancestor = parent; ancestor != none; ancestor = owner.nodes[ancestor].parent)
            owner.nodes[ancestor].subtree_handles -= handles;
    }
    ++owner.ownership_revision;
}
void Record::erase() {
    store(store_).erase(*this);
}
Record Record::clone() const {
    (void)store(store_).check(*this);
    return store_->copy(slot_, std::nullopt, {}, std::nullopt);
}
Record Record::copy_to(const Record& parent, std::string_view kind, std::optional<std::size_t> ordinal) const {
    (void)store(store_).check(*this); (void)store_->check(parent);
    return store_->copy(slot_, parent.slot_, kind, ordinal);
}

Document::Document(std::shared_ptr<const Schema> schema, const RecordInit& root) : store_(std::make_shared<ModelStore>(std::move(schema))) {
    store_->root = store_->build(root);
    store_->nodes[store_->root].kind = 0;
}
std::shared_ptr<const Schema> Document::schema() const noexcept { return store_ ? store_->schema : nullptr; }
Record Document::root() const {
    if (!store_) throw std::out_of_range("document was moved");
    return Record{store_, store_->root};
}
Record Document::create(const RecordInit& initial) {
    if (!store_) throw std::out_of_range("document was moved");
    return Record{store_, store_->build(initial)};
}
Document Document::clone() const {
    if (!store_) throw std::out_of_range("document was moved");
    const auto initial = store_->snapshot(store_->root);
    auto copied = std::make_shared<ModelStore>(store_->schema);
    copied->root = copied->build(initial, true);
    copied->nodes[copied->root].kind = 0;
    copied->remap_copy(*store_, store_->root, copied->root);
    return Document{std::move(copied)};
}

Document detail::ComparisonProjection::without_disabled(const Document& source, std::span<const std::string> paths) {
    auto projected = source.clone();
    auto& owner = *projected.store_;
    std::unordered_set<std::string_view> selection_kinds;
    for (const auto& record : owner.definitions().records)
        for (const auto& reference : record.references) if (const auto& selection = reference.selection) {
            selection_kinds.insert(selection->kind);
            selection_kinds.insert(selection->path.begin(), selection->path.end());
        }

    std::vector<Record> members;
    members.reserve(paths.size());
    for (const auto& path : paths) {
        auto member = one(projected.root(), path);
        if (!member.has("Enabled") || member.boolean("Enabled"))
            throw std::invalid_argument("comparison omissions require disabled records");
        members.push_back(std::move(member));
    }
    // An unreferenced subtree cannot change a surviving lookup through a
    // reference. Removing another child kind also leaves lookup path steps
    // and candidate lists intact. The ordinary erase still checks incoming
    // relationships, parent constraints and each affected target.
    for (const auto& member : members) {
        const auto& node = owner.check(member);
        const auto& definition = owner.definitions().records[node.type];
        const bool changes_scope = definition.has_prefix_choices || selection_kinds.contains(member.kind());
        owner.erase(member, changes_scope);
    }
    projected.validate();
    return projected;
}
ModelMemory Document::memory() const noexcept {
    if (!store_) return {};
    ModelMemory result{store_->live_count, store_->nodes.capacity() * sizeof(ModelStore::Node), 0,
                       store_->lists.capacity() * sizeof(ModelStore::Children), 0};
    for (const auto& pool : store_->pools) {
        const auto values = pool.memory();
        result.identity_capacity_bytes += values.identity_capacity_bytes;
        result.value_capacity_bytes += values.value_capacity_bytes;
        result.text_capacity_bytes += values.text_capacity_bytes;
        result.selector_capacity_bytes += values.selector_capacity_bytes;
    }
    for (const auto& list : store_->lists) result.child_capacity_bytes += list.slots.capacity() * sizeof(std::uint32_t);
    result.reference_capacity_bytes = store_->incoming.bucket_count() * sizeof(void*)
        + store_->incoming.size() * sizeof(ModelStore::Incoming::value_type);
    for (const auto& [target, edges] : store_->incoming) { (void)target; result.reference_capacity_bytes += edges.capacity() * sizeof(ModelStore::Address); }
    result.selection_index_capacity_bytes = store_->selection_sources.capacity() * sizeof(std::uint32_t);
    result.calculation_capacity_bytes = store_->active_calculations.capacity() * sizeof(store_->active_calculations.front());
    return result;
}
void Document::validate() const {
    if (!store_) throw std::out_of_range("document was moved");
    std::vector<std::uint64_t> views(store_->nodes.size());
    ModelStore::Incoming expected;
    std::vector<std::uint32_t> expected_selections;
    for (std::uint32_t slot = 0; slot < store_->nodes.size(); ++slot)
        if (store_->nodes[slot].generation & 1u)
            for (auto parent = slot; parent != none; parent = store_->nodes[parent].parent)
                views[parent] += store_->nodes[slot].handles;
    for (std::uint32_t slot = 0; slot < store_->nodes.size(); ++slot) {
        const auto& node = store_->nodes[slot];
        if (!(node.generation & 1u)) continue;
        if (node.subtree_handles != views[slot]) throw std::logic_error("model ownership view count mismatch");
        if (store_->pools[node.type].owner(node.row) != slot) throw std::logic_error("model row owner mismatch");
        const auto& declared = store_->definition(slot);
        if (declared.has_selections) expected_selections.push_back(slot);
        for (std::size_t i = 0; i != declared.references.size(); ++i)
            if (const auto target = store_->pools[node.type].reference(node.row, declared.references[i].field)) {
                store_->check_link(slot, *target, declared.references[i]);
                expected[target->slot].push_back({slot, static_cast<std::uint16_t>(i)});
            }
        store_->check_property_cycles(slot);
        store_->check_record(slot);
        for (const auto& rule : store_->definitions().records[node.type].children) {
            const auto count = store_->count(slot, rule.name);
            if (count < rule.minimum || (rule.maximum && count > *rule.maximum)) throw std::logic_error("model child count outside schema");
        }
        for (const auto child : store_->children(slot)) {
            const auto& item = store_->nodes[child];
            if (!(item.generation & 1u) || item.parent != slot) throw std::logic_error("model child ownership mismatch");
            const auto& rule = store_->definitions().child(node.type, item.kind);
            if (std::find(rule.types.begin(), rule.types.end(), item.type) == rule.types.end()) throw std::logic_error("model owned type mismatch");
        }
    }
    if (expected.size() != store_->incoming.size()) throw std::logic_error("incoming index has unexpected targets");
    auto actual_selections = store_->selection_sources;
    std::sort(actual_selections.begin(), actual_selections.end());
    if (actual_selections != expected_selections) throw std::logic_error("selection source index differs from current records");
    store_->check_selections();
    const auto order = [](const ModelStore::Address& a, const ModelStore::Address& b) {
        return a.source < b.source || (a.source == b.source && a.field < b.field);
    };
    for (auto& [target, edges] : expected) {
        const auto found = store_->incoming.find(target);
        if (found == store_->incoming.end()) throw std::logic_error("incoming index is missing a target");
        auto actual = found->second;
        std::sort(actual.begin(), actual.end(), order); std::sort(edges.begin(), edges.end(), order);
        if (actual != edges) throw std::logic_error("incoming index differs from authoritative references");
    }
}

struct detail::Assembler::Impl {
    std::shared_ptr<ModelStore> store;
    std::uint64_t tag;

    explicit Impl(std::shared_ptr<const Schema> schema) : store(std::make_shared<ModelStore>(std::move(schema))) {
        static std::atomic<std::uint64_t> next{1};
        auto candidate = next.load(std::memory_order_relaxed);
        for (;;) {
            if (candidate == std::numeric_limits<std::uint64_t>::max()) throw std::length_error("assembly identity exhausted");
            if (next.compare_exchange_weak(candidate, candidate + 1, std::memory_order_relaxed)) break;
        }
        tag = candidate;
    }
    ModelStore& live() const {
        if (!store) throw std::logic_error("assembly was finished or aborted");
        return *store;
    }
    std::uint16_t check(Type type) const {
        if (type.owner_ != live().schema.get()) throw std::invalid_argument("assembly type belongs to another schema");
        return type.index_;
    }
    std::uint32_t check(Node node) const {
        const auto& nodes = live().nodes;
        if (node.owner_ != tag || node.index_ >= nodes.size() || !(nodes[node.index_].generation & 1u))
            throw std::out_of_range("node is unavailable in this assembly");
        return node.index_;
    }
    Node append(Type type, std::vector<FieldValue>& values, std::optional<Node> parent, std::string_view kind,
                bool copying = false);
};

detail::Assembler::Assembler(std::shared_ptr<const Schema> schema) : impl_(std::make_unique<Impl>(std::move(schema))) {}
detail::Assembler::~Assembler() = default;
void detail::Assembler::abort() noexcept { impl_->store.reset(); }
detail::Assembler::Type detail::Assembler::type(std::string_view name) const {
    const auto& store = impl_->live();
    return Type{store.schema.get(), store.definitions().type(name)};
}
detail::Field detail::Assembler::field(Type type, std::string_view name) const {
    return impl_->live().pools[impl_->check(type)].layout().field(name);
}
const FieldDefinition& detail::Assembler::definition(Type type, Field field) const {
    return impl_->live().pools[impl_->check(type)].layout().definition(field);
}
detail::Assembler::Node detail::Assembler::append(Type type, std::vector<FieldValue>& values,
        std::optional<Node> parent, std::string_view kind) {
    try {
        for (const auto& value : values)
            if (std::holds_alternative<Record>(value.value)) throw ReferenceError("use assembly nodes to resolve relationships");
        return impl_->append(type, values, parent, kind);
    } catch (...) { impl_->store.reset(); throw; }
}
detail::Assembler::Node detail::Assembler::Impl::append(Type type, std::vector<FieldValue>& values,
        std::optional<Node> parent, std::string_view kind, bool copying) {
    auto& store = live();
    const auto type_id = check(type);
    const auto parent_id = parent ? check(*parent) : none;
    const auto kind_id = parent ? store.definitions().name(kind) : store.definitions().name("");
    if (parent) {
        const auto& rule = store.definitions().child(store.nodes[parent_id].type, kind_id);
        if (std::find(rule.types.begin(), rule.types.end(), type_id) == rule.types.end())
            throw std::invalid_argument("wrong assembled child type");
    } else if (store.root != none || !kind.empty()) throw std::invalid_argument("assembly requires exactly one unnamed root");
    const auto& declared = store.definitions().records[type_id];
    for (const auto& reference : declared.references) {
        const bool supplied = std::any_of(values.begin(), values.end(), [&](const auto& item) { return item.field == reference.field; });
        if (!supplied && reference.indexed) {
            if (!reference.indexed->optional) values.push_back({reference.field, reference.indexed->cleared});
        } else if (!supplied && !reference.required) values.push_back({reference.field, Null{}});
    }
    if (store.nodes.size() >= none) throw std::length_error("too many assembled records");
    capacity(store.nodes, store.nodes.size() + 1);
    if (declared.has_selections) capacity(store.selection_sources, store.selection_sources.size() + 1);
    if (parent) (void)store.ensure_children(parent_id, store.children(parent_id).size() + 1);
    const auto slot = static_cast<std::uint32_t>(store.nodes.size());
    const auto position = parent ? store.append_ordinal(parent_id, kind_id) : 0u;
    if (declared.has_ordinal_values && parent && !copying)
        ModelStore::pack_ordinal_values(store.pools[type_id], values, position);
    const auto row = store.pools[type_id].append_consuming(values, slot);
    store.nodes.push_back({1, row, parent_id, none, 0, 0, type_id, kind_id, position});
    if (parent) store.lists[store.nodes[parent_id].children].slots.push_back(slot);
    else store.root = slot;
    ++store.live_count;
    if (declared.has_selections) store.selection_sources.push_back(slot);
    return Node{tag, slot};
}
detail::Assembler::CopyType detail::Assembler::copy_type(std::string_view source, std::string_view target,
        std::initializer_list<NamedValue> defaults, std::initializer_list<std::string_view> omitted_children) const {
    const auto& store = impl_->live();
    const auto from = type(source), to = type(target);
    const auto& source_layout = store.pools[from.index_].layout();
    const auto& target_layout = store.pools[to.index_].layout();
    CopyType result{from, to, {}, {}, {omitted_children.begin(), omitted_children.end()}};
    for (const auto& item : defaults) result.defaults.push_back({target_layout.field(item.name), item.value});
    for (std::size_t i = 0; i != source_layout.size(); ++i) {
        const auto from_field = source_layout.field(i);
        const auto& before = source_layout.definition(from_field);
        for (std::size_t j = 0; j != target_layout.size(); ++j) {
            const auto to_field = target_layout.field(j);
            const auto& after = target_layout.definition(to_field);
            if (before.name == after.name && before.kind == after.kind && !std::ranges::any_of(result.defaults,
                    [&](const FieldValue& item) { return item.field == to_field; })) {
                result.fields.emplace_back(from_field, to_field);
                break;
            }
        }
    }
    return result;
}

detail::Assembler::Node detail::Assembler::copy_subtree(Node source, Node parent, std::string_view kind, std::span<const CopyType> types) {
    try {
        auto& store = impl_->live();
        const auto source_slot = impl_->check(source);
        for (auto owner = impl_->check(parent); owner != none; owner = store.nodes[owner].parent)
            if (owner == source_slot) throw std::invalid_argument("cannot assemble a copy inside its source");
        std::vector<FieldValue> fields;
        const auto projection = [&](std::uint16_t type_id) -> const CopyType* {
            for (const auto& item : types) if (item.source.index_ == type_id) return &item;
            return nullptr;
        };
        const auto copy_row = [&](Node before, Node parent, std::string_view kind) {
            const auto slot = impl_->check(before);
            const auto row = store.nodes[slot];
            const auto& pool = store.pools[row.type];
            const auto& layout = pool.layout();
            fields.clear();
            const auto copy_value = [&](Field from, Field to) {
                if (!pool.has(row.row, from)) return;
                const auto& declared = layout.definition(from);
                const bool reference = declared.kind == FieldKind::reference || declared.kind == FieldKind::integer_or_reference;
                fields.push_back({to, reference && pool.reference(row.row, from)
                    ? store.get(slot, declared.name) : pool.get(row.row, from)});
            };
            if (const auto* mapped = projection(row.type)) {
                fields.assign(mapped->defaults.begin(), mapped->defaults.end());
                for (const auto& [from, to] : mapped->fields) copy_value(from, to);
                return impl_->append(mapped->target, fields, parent, kind, true);
            }
            for (std::size_t i = 0; i != layout.size(); ++i) copy_value(layout.field(i), layout.field(i));
            return impl_->append(Type{store.schema.get(), row.type}, fields, parent, kind, true);
        };
        const auto copied = copy_row(source, parent, kind);
        std::unordered_map<std::uint32_t, std::uint32_t> mapping{{source.index_, copied.index_}};
        std::vector<std::pair<Node, Node>> pairs{{source, copied}};
        for (std::size_t i = 0; i != pairs.size(); ++i) {
            const auto [before, after] = pairs[i];
            const auto* mapped = projection(store.nodes[before.index_].type);
            for (const auto child : children(before)) {
                const auto& child_kind = store.definitions().names[store.nodes[child.index_].kind];
                if (mapped && std::ranges::find(mapped->omitted_children, child_kind) != mapped->omitted_children.end()) continue;
                const auto duplicate = copy_row(child, after, child_kind);
                mapping.emplace(child.index_, duplicate.index_);
                pairs.emplace_back(child, duplicate);
            }
        }
        for (const auto& [before, after] : pairs) {
            (void)before;
            const auto& row = store.nodes[after.index_];
            auto& pool = store.pools[row.type];
            for (const auto& ref : store.definition(after.index_).references)
                if (const auto saved = pool.reference(row.row, ref.field)) {
                    const auto target = mapping.find(saved->slot);
                    if (target == mapping.end()) throw ReferenceError("assembled copy has a target outside its subtree");
                    pool.bind_reference(row.row, ref.field, {target->second, store.nodes[target->second].generation});
                }
        }
        return copied;
    } catch (...) { impl_->store.reset(); throw; }
}
void detail::Assembler::resolve(Node source, std::string_view field, Node target) {
    try {
        auto& store = impl_->live();
        const auto source_id = impl_->check(source), target_id = impl_->check(target);
        const auto& node = store.nodes[source_id];
        const auto& declared = store.definition(source_id);
        const auto found = declared.reference_names.find(field);
        if (found == declared.reference_names.end()) throw ReferenceError("undeclared assembly relationship");
        const auto& rule = declared.references[found->second];
        const detail::TargetId target_value{target_id, store.nodes[target_id].generation};
        store.check_link(source_id, target_value, rule, none, none, no_kind, nullptr, false);
        store.pools[node.type].bind_reference(node.row, rule.field, target_value);
    } catch (...) { impl_->store.reset(); throw; }
}
Value detail::Assembler::get(Node token, Field field) const {
    const auto& store = impl_->live();
    const auto slot = impl_->check(token);
    const auto& node = store.nodes[slot];
    const auto& rows = store.pools[node.type];
    const auto& definition = rows.layout().definition(field);
    if (definition.kind == FieldKind::reference
            || (definition.kind == FieldKind::integer_or_reference && rows.reference(node.row, field)))
        throw ReferenceError("construction scalar reads do not publish relationships");
    auto value = rows.get(node.row, field);
    if (std::holds_alternative<Null>(value) && definition.ordinal_on_null)
        return ModelStore::offset(store.ordinal(slot), 0);
    return value;
}
bool detail::Assembler::has(Node token, Field field) const {
    const auto& store = impl_->live();
    const auto& node = store.nodes[impl_->check(token)];
    return store.pools[node.type].has(node.row, field);
}
std::optional<std::size_t> detail::Assembler::target_ordinal(Node token, Field field) const {
    const auto& store = impl_->live();
    const auto& node = store.nodes[impl_->check(token)];
    const auto target = store.pools[node.type].reference(node.row, field);
    return target ? std::optional{store.ordinal(target->slot)} : std::nullopt;
}
bool detail::Assembler::unresolved(Node token, Field field) const {
    const auto& store = impl_->live();
    const auto& node = store.nodes[impl_->check(token)];
    const auto& rows = store.pools[node.type];
    return rows.has(node.row, field) && !rows.reference(node.row, field)
        && std::holds_alternative<UnresolvedReference>(rows.get(node.row, field));
}
std::string detail::Assembler::path(Node node) const {
    return impl_->live().path(impl_->check(node));
}

std::vector<detail::Assembler::Node> detail::Assembler::children(Node token, std::string_view name) const {
    const auto& store = impl_->live();
    const auto slot = impl_->check(token);
    const auto kind = store.definitions().name(name);
    std::vector<Node> result;
    for (const auto child : store.children(slot)) if (name.empty() || store.nodes[child].kind == kind)
        result.push_back(Node{impl_->tag, child});
    return result;
}
void detail::Assembler::update(Node token, std::vector<FieldValue>& values) {
    try {
        auto& store = impl_->live();
        const auto& node = store.nodes[impl_->check(token)];
        for (const auto& value : values) if (std::holds_alternative<Record>(value.value))
            throw ReferenceError("use assembly nodes to resolve relationships");
        store.pools[node.type].update_consuming(node.row, values);
    } catch (...) { impl_->store.reset(); throw; }
}
void detail::Assembler::remove_optional(Node token, Field field) {
    try {
        auto& store = impl_->live();
        const auto& node = store.nodes[impl_->check(token)];
        auto& rows = store.pools[node.type];
        const auto& declared = rows.layout().definition(field);
        if (declared.required || declared.kind == FieldKind::reference || declared.kind == FieldKind::integer_or_reference)
            throw std::invalid_argument("assembly can remove only optional scalar data");
        if (rows.has(node.row, field)) rows.remove(node.row, field);
    } catch (...) { impl_->store.reset(); throw; }
}
void detail::Assembler::erase_leaf(Node token) {
    try {
        auto& store = impl_->live();
        const auto slot = impl_->check(token);
        if (slot == store.root || !store.children(slot).empty() || store.definition(slot).can_be_target)
            throw std::invalid_argument("assembly can erase only leaves outside the reference domains");
        store.unlink(slot);
        store.destroy_one(slot, false);
    } catch (...) { impl_->store.reset(); throw; }
}
void detail::Assembler::reorder_children(Node parent, std::span<const Node> order) {
    auto& store = impl_->live();
    const auto slot = impl_->check(parent);
    const auto& original = store.children(slot);
    if (store.definition(slot).children.size() != 1 || original.size() != order.size())
        throw std::invalid_argument("assembly reordering requires the full homogeneous collection");
    if (order.empty()) return;
    std::vector<std::uint32_t> sorted;
    sorted.reserve(order.size());
    std::vector<bool> used(order.size());
    for (const auto token : order) {
        const auto child = impl_->check(token);
        const auto& node = store.nodes[child];
        if (node.parent != slot || used[node.ordinal])
            throw std::invalid_argument("assembly child order must contain each child once");
        used[node.ordinal] = true;
        sorted.push_back(child);
    }
    std::ranges::copy(sorted, store.lists[store.nodes[slot].children].slots.begin());
    for (std::size_t i = 0; i < sorted.size(); ++i)
        store.nodes[sorted[i]].ordinal = static_cast<std::uint32_t>(i);
}
void detail::Assembler::move_collection_suffix(Node source, Node destination, std::size_t first) {
    auto& store = impl_->live();
    const auto from = impl_->check(source), to = impl_->check(destination);
    const auto size = store.children(from).size();
    if (from == to || store.nodes[from].parent == none || store.nodes[from].parent != store.nodes[to].parent ||
        store.nodes[from].type != store.nodes[to].type || !store.children(to).empty() || first > size)
        throw std::invalid_argument("assembly collection split requires an empty matching sibling");
    const auto& children = store.definition(from).children;
    if (children.size() != 1 || first < children.front().minimum)
        throw std::invalid_argument("cannot split this assembly collection");
    if (first == size) return;
    store.ensure_children(to, size - first);
    const auto from_list = store.nodes[from].children;
    auto& original = store.lists[from_list].slots;
    auto& moved = store.lists[store.nodes[to].children].slots;
    moved.assign(original.begin() + static_cast<std::ptrdiff_t>(first), original.end());
    original.resize(first);
    for (std::size_t i = 0; i != moved.size(); ++i) {
        auto& child = store.nodes[moved[i]];
        child.parent = to;
        child.ordinal = static_cast<std::uint32_t>(i);
    }
    if (original.empty()) {
        store.release_list(from_list);
        store.nodes[from].children = none;
    }
}
void detail::Assembler::erase_closed_subtrees(std::span<const Node> roots) {
    if (roots.empty()) return;
    auto& store = impl_->live();
    std::vector<bool> erased(store.nodes.size());
    std::vector<std::uint32_t> nodes;
    for (const auto root : roots) {
        const auto slot = impl_->check(root);
        if (slot == store.root) throw std::invalid_argument("cannot discard the assembly root");
        nodes.push_back(slot);
    }
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto slot = nodes[i];
        if (erased[slot]) throw std::invalid_argument("discarded subtrees must be disjoint");
        erased[slot] = true;
        const auto& children = store.children(slot);
        nodes.insert(nodes.end(), children.begin(), children.end());
    }
    for (std::uint32_t slot = 0; slot != store.nodes.size(); ++slot) {
        const auto& node = store.nodes[slot];
        if (!(node.generation & 1u) || erased[slot]) continue;
        for (const auto& rule : store.definition(slot).references)
            if (const auto target = store.pools[node.type].reference(node.row, rule.field); target && erased[target->slot])
                throw ReferenceError("cannot discard assembly rows referenced by retained content");
    }
    for (const auto root : roots) store.unlink(impl_->check(root));
    for (auto it = nodes.rbegin(); it != nodes.rend(); ++it) store.destroy_one(*it, false);
}
Document detail::Assembler::finish() {
    try {
        auto& store = impl_->live();
        if (store.root == none) throw std::invalid_argument("assembly has no root");
        store.activate_unpublished(store.root);
        ModelStore::Incoming incoming;
        for (std::uint32_t slot = 0; slot != store.nodes.size(); ++slot) {
            const auto& node = store.nodes[slot];
            if (!(node.generation & 1u)) continue;
            const auto& declared = store.definition(slot);
            for (const auto& rule : declared.children) {
                const auto count = store.count(slot, rule.name);
                if (count < rule.minimum || (rule.maximum && count > *rule.maximum))
                    throw std::invalid_argument("assembled child count is outside declared bounds");
            }
            for (std::size_t i = 0; i != declared.references.size(); ++i) {
                const auto& rule = declared.references[i];
                if (const auto target = store.pools[node.type].reference(node.row, rule.field)) {
                    store.check_link(slot, *target, rule, none, none, no_kind, nullptr, false);
                    incoming[target->slot].push_back({slot, static_cast<std::uint16_t>(i)});
                }
            }
            store.check_property_cycles(slot);
        }
        store.incoming.swap(incoming);
        for (std::uint32_t slot = 0; slot != store.nodes.size(); ++slot) {
            const auto& node = store.nodes[slot];
            if (!(node.generation & 1u)) continue;
            for (const auto& rule : store.definition(slot).references)
                if (const auto target = store.pools[node.type].reference(node.row, rule.field)) store.check_link(slot, *target, rule);
            store.check_record(slot);
        }
        store.check_selections();
        return Document{std::exchange(impl_->store, {})};
    } catch (...) { impl_->store.reset(); throw; }
}

} // namespace diptrace
