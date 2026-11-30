#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/detail/library_import.hpp>

#include <array>
#include <functional>
#include <unordered_map>

namespace diptrace::detail {

// Saved keys are distinct from the current ordinal. A repeated key can never
// select either record, even if one later moves or disappears.
class SavedRouteKeys {
public:
    void remember(std::int64_t key, std::size_t position);
    [[nodiscard]] std::optional<std::size_t> find(std::int64_t key) const;
private:
    std::unordered_map<std::int64_t, std::optional<std::size_t>> positions_;
};

struct SavedWire {
    struct End { std::int64_t mode, object, point, owner; };
    LibraryImport::Node object;
    std::int64_t key, group;
    std::array<End, 2> ends;
    std::vector<LibraryImport::Node> points;
};

struct SavedRoutes {
    explicit SavedRoutes(std::vector<SavedWire> rows);

    std::vector<SavedWire> wires;
    SavedRouteKeys keys;
    std::optional<std::size_t> active;
};

struct SavedRouteOwner {
    LibraryImport::Node object;
    SavedRoutes routes;
};

struct SavedRouteCollection {
    std::vector<SavedRouteOwner> owners;
    SavedRouteKeys keys;
    [[nodiscard]] std::optional<LibraryImport::Node> target(std::int64_t key) const;
};

struct SavedBusConnector {
    LibraryImport::Node object;
    std::int64_t bus;
};

struct SavedRouteLabel {
    LibraryImport::Node object;
    std::int64_t net, bus;
};

struct SavedConnectivity {
    using PinLookup = std::function<std::optional<LibraryImport::Node>(std::int64_t part, std::int64_t pin)>;

    SavedRouteCollection nets, buses;
    SavedRouteKeys connector_keys;
    std::vector<SavedBusConnector> connectors;
    std::vector<SavedRouteLabel> labels;

    void bind(LibraryImport&, const PinLookup&, bool clamp_segments, std::string_view format,
              const Diagnostics* normalize) const;
};

struct WireTargets {
    std::optional<LibraryImport::Node> target, start;
};

struct SavedPinMembership {
    std::optional<std::size_t> first_net;
    bool multiple = false;

    void add(std::size_t net) {
        if (first_net) multiple = true;
        else first_net = net;
    }
};

void bind_saved_active_route(LibraryImport&, LibraryImport::Node, std::string_view type, SavedRoutes&,
                             std::int64_t line, std::int64_t point);
[[nodiscard]] WireTargets saved_wire_segment(const SavedWire&, std::int64_t point, bool clamp);
void bind_saved_wire_end(LibraryImport&, const SavedWire&, bool bus, std::size_t side, const WireTargets& = {});

} // namespace diptrace::detail
