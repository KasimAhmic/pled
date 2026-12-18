#include "config_parser.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <new>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "animation.hpp"
#include "color.hpp"
#include "configuration.hpp"
#include "power.hpp"
#include "schedule.hpp"

namespace {
  enum class Kind { Object, Array, Text, Integer, Boolean };

  struct Node {
    Kind kind{};
    std::uint16_t end{};
    std::string_view key;
    std::string_view text;
    std::uint32_t number{};
  };

  using Json = nlohmann::json;

  class Document final : public Json::json_sax_t {
  public:
    void reset() {
      this->count_ = 0;
      this->depth_ = 0;
      this->used_  = 0;
      this->key_   = {};
    }

    bool number_unsigned(number_unsigned_t value) override {
      if (value > std::numeric_limits<std::uint32_t>::max()) {
        return false;
      }

      return this->append(Kind::Integer, static_cast<std::uint32_t>(value));
    }

    bool boolean(bool value) override {
      return this->append(Kind::Boolean, value);
    }

    bool null() override {
      return false;
    }

    bool number_integer(number_integer_t) override {
      return false;
    }

    bool number_float(number_float_t, const string_t&) override {
      return false;
    }

    bool binary(binary_t&) override {
      return false;
    }

    bool parse_error(std::size_t, const std::string&, const Json::exception&) override {
      return false;
    }

    bool start_array(std::size_t) override {
      return this->begin(Kind::Array);
    }

    bool start_object(std::size_t) override {
      return this->begin(Kind::Object);
    }

    bool end_array() override {
      return this->close();
    }

    bool end_object() override {
      return this->close();
    }

    bool key(string_t& key) override {
      if (!this->depth_ || key.empty() || key.size() > 24) {
        return false;
      }

      const auto parent = this->stack_[this->depth_ - 1];

      for (unsigned child_index = parent + 1; child_index < this->count_; child_index = this->nodes_[child_index].end) {
        if (this->nodes_[child_index].key == key) {
          return false;
        }
      }

      return this->store(key, this->key_);
    }

    bool string(string_t& value) override {
      std::string_view text;

      return value.size() <= 64 && this->store(value, text) && this->append(Kind::Text, 0, text);
    }

    [[nodiscard]] const Node& root() const {
      return this->nodes_[0];
    }

    [[nodiscard]] const Node* field(const Node& parent, std::string_view key) const {
      if (parent.kind != Kind::Object) {
        return nullptr;
      }

      for (auto child_index = this->index(parent) + 1; child_index < parent.end;
           child_index      = this->nodes_[child_index].end) {
        if (this->nodes_[child_index].key == key) {
          return &this->nodes_[child_index];
        }
      }

      return nullptr;
    }

    [[nodiscard]] bool fields(const Node& parent, std::initializer_list<std::string_view> allowed) const {
      if (parent.kind != Kind::Object) {
        return false;
      }

      for (auto child_index = this->index(parent) + 1; child_index < parent.end;
           child_index      = this->nodes_[child_index].end) {
        if (std::ranges::find(allowed, this->nodes_[child_index].key) == allowed.end()) {
          return false;
        }
      }

      return true;
    }

    template <class Function>
    bool array(const Node* parent, unsigned min, unsigned max, Function consume) const {
      if (!parent || parent->kind != Kind::Array) {
        return false;
      }

      unsigned count = 0;

      for (auto child_index = this->index(*parent) + 1; child_index < parent->end;
           child_index      = this->nodes_[child_index].end) {
        if (count >= max || !consume(count, this->nodes_[child_index])) {
          return false;
        }

        ++count;
      }

      return count >= min;
    }

  private:
    std::array<Node, 1024> nodes_{};
    std::array<char, 8192> text_{};
    std::array<unsigned, 8> stack_{};
    unsigned count_{}, depth_{}, used_{};
    std::string_view key_{};

    [[nodiscard]] unsigned index(const Node& node) const {
      return static_cast<unsigned>(&node - this->nodes_.data());
    }

    bool store(std::string_view value, std::string_view& view) {
      if (value.size() > this->text_.size() - this->used_) {
        return false;
      }

      std::ranges::copy(value, this->text_.begin() + this->used_);
      view = {this->text_.data() + this->used_, value.size()};
      this->used_ += static_cast<unsigned>(value.size());

      return true;
    }

    bool append(Kind kind, std::uint32_t number = 0, std::string_view text = {}) {
      if (this->count_ == this->nodes_.size()) {
        return false;
      }

      this->nodes_[this->count_] = {kind, static_cast<std::uint16_t>(this->count_ + 1), this->key_, text, number};
      ++this->count_;
      this->key_ = {};

      return true;
    }

    bool begin(Kind kind) {
      if (this->depth_ == this->stack_.size() || !this->append(kind)) {
        return false;
      }

      this->stack_[this->depth_++] = this->count_ - 1;

      return true;
    }

    bool close() {
      if (!this->depth_) {
        return false;
      }

      this->nodes_[this->stack_[--this->depth_]].end = static_cast<std::uint16_t>(this->count_);

      return true;
    }
  };

  template <class Integer>
  bool integer(const Node* node, Integer& target) {
    if (!node || node->kind != Kind::Integer || node->number > std::numeric_limits<Integer>::max()) {
      return false;
    }

    target = static_cast<Integer>(node->number);

    return true;
  }

  using namespace pled;

  bool color(const Document& doc, const Node* node, Color& target) {
    std::array<std::uint8_t, 4> values{};

    if (!doc.array(node, 4, 4, [&](unsigned channel_index, const Node& field_node) {
          return integer(&field_node, values[channel_index]);
        })) {
      return false;
    }

    target = {values[0], values[1], values[2], values[3]};

    return true;
  }

  template <class Enum, std::size_t enum_count>
  bool enumeration(const Node* node, const std::array<std::string_view, enum_count>& values, Enum& target) {
    if (!node || node->kind != Kind::Text) {
      return false;
    }

    const auto found = std::ranges::find(values, node->text);

    if (found == values.end()) {
      return false;
    }

    target = static_cast<Enum>(found - values.begin());

    return true;
  }

  bool effect(const Document& doc, const Node* node, Effect& target) {
    if (!node ||
        !doc.fields(*node,
                    {"kind", "color", "target", "period", "duration", "repeats", "brightness", "trail", "steps"})) {
      return false;
    }

    constexpr std::array<std::string_view, 6> kinds{"static", "blink", "fade", "rainbow", "chase", "sequence"};
    const auto* kind     = doc.field(*node, "kind");
    const bool old_chase = kind && kind->kind == Kind::Text && kind->text == "legacy";

    if ((!old_chase && !enumeration(kind, kinds, target.kind)) ||
        !color(doc, doc.field(*node, "color"), target.color)) {
      return false;
    }

    const auto number = [&](std::string_view name, auto& value) {
      const auto* field_node = doc.field(*node, name);

      return !field_node || integer(field_node, value);
    };

    std::uint32_t old_duration{};
    std::uint16_t old_repeats{};

    if (!number("period", target.period_ms) || !number("duration", old_duration) || !number("repeats", old_repeats) ||
        !number("brightness", target.brightness) || !number("trail", target.trail)) {
      return false;
    }

    if (const auto* end = doc.field(*node, "target"); end && !color(doc, end, target.target)) {
      return false;
    }

    if (const auto *steps = doc.field(*node, "steps");
        steps && !doc.array(steps, 1, target.steps.size(), [&](unsigned step_index, const Node& step) {
          ++target.step_count;

          return color(doc, &step, target.steps[step_index]);
        })) {
      return false;
    }

    if (!valid(target)) {
      return false;
    }

    if (old_chase) {
      target.kind      = EffectKind::Chase;
      target.color     = {16, 0, 0};
      target.period_ms = 300;
      target.trail     = 128;
    }

    return true;
  }

  bool schedule(const Document& doc, const Node* node, Schedule& target, bool global) {
    if (!node) {
      return true;
    }

    constexpr std::array<std::string_view, 4> modes{"device", "on", "off", "daily"};

    if (!doc.fields(*node, {"mode", "onMinute", "offMinute"}) ||
        !enumeration(doc.field(*node, "mode"), modes, target.mode)) {
      return false;
    }

    const auto* start = doc.field(*node, "onMinute");
    const auto* end   = doc.field(*node, "offMinute");

    if (target.mode == ScheduleMode::Daily) {
      return integer(start, target.on_minute) && integer(end, target.off_minute) && valid_schedule(target, global);
    }

    return !start && !end && valid_schedule(target, global);
  }

  bool output(const Document& doc, const Node& node, Output& target) {
    if (!doc.fields(node,
                    {"name",
                     "protocol",
                     "drive",
                     "pins",
                     "order",
                     "count",
                     "copies",
                     "activeLow",
                     "effect",
                     "schedule"})) {
      return false;
    }

    if (const auto* name = doc.field(node, "name"); name && (name->kind != Kind::Text || name->text.size() > 48)) {
      return false;
    }

    constexpr std::array<std::string_view, 7> protocols{"single", "strip", "rgb", "rgbw", "ws2812", "sk6812", "apa102"};
    constexpr std::array<std::string_view, 2> drives{"pwm", "digital"};

    if (!enumeration(doc.field(node, "protocol"), protocols, target.protocol) ||
        !enumeration(doc.field(node, "drive"), drives, target.drive)) {
      return false;
    }

    const auto type      = *geometry(target.protocol);
    const auto* polarity = doc.field(node, "activeLow");
    const auto* order    = doc.field(node, "order");

    if (!polarity || polarity->kind != Kind::Boolean || !order || order->kind != Kind::Text ||
        order->text.size() != (type.addressable ? type.channels : 0u)) {
      return false;
    }

    target.active_low = polarity->number != 0;
    target.order      = {};
    std::ranges::copy(order->text, target.order.begin());

    return schedule(doc, doc.field(node, "schedule"), target.schedule, false) &&
           doc.array(doc.field(node, "pins"),
                     type.pins,
                     type.pins,
                     [&](unsigned pin_index, const Node& pin) { return integer(&pin, target.pins[pin_index]); }) &&
           integer(doc.field(node, "count"), target.count) && integer(doc.field(node, "copies"), target.copies) &&
           effect(doc, doc.field(node, "effect"), target.effect);
  }

  bool power_model(const Document& doc, const Node& field_node, const Configuration& config, Power& power) {
    if (!doc.fields(field_node,
                    {"mode",
                     "inputMv",
                     "inputMa",
                     "pathMa",
                     "externalMv",
                     "externalMa",
                     "externalPathMa",
                     "regulatorMa",
                     "reserveMa",
                     "efficiency",
                     "margin",
                     "additional",
                     "loads"})) {
      return false;
    }

    constexpr std::array<std::string_view, 3> modes{"usb", "shared", "dedicated"};
    constexpr std::array<std::string_view, 3> rails{"vbus", "3v3", "external"};

    if (!enumeration(doc.field(field_node, "mode"), modes, power.mode)) {
      return false;
    }

    const auto number = [&](std::string_view key, unsigned& dst) { return integer(doc.field(field_node, key), dst); };

    if (!number("inputMv", power.input_mv) || !number("inputMa", power.input_ma) || !number("pathMa", power.path_ma) ||
        !number("externalMv", power.external_mv) || !number("externalMa", power.external_ma) ||
        !number("externalPathMa", power.external_path_ma) || !number("regulatorMa", power.regulator_ma) ||
        !number("reserveMa", power.reserve_ma) || !number("efficiency", power.efficiency) ||
        !number("margin", power.margin)) {
      return false;
    }

    if (const auto *extra = doc.field(field_node, "additional");
        extra && !doc.array(extra, 0, power.additional.size(), [&](unsigned supply_index, const Node& rail) {
          auto& supply = power.additional[supply_index];
          ++power.supply_count;

          return doc.fields(rail, {"mv", "ma", "pathMa"}) && integer(doc.field(rail, "mv"), supply.mv) &&
                 integer(doc.field(rail, "ma"), supply.ma) && integer(doc.field(rail, "pathMa"), supply.path_ma);
        })) {
      return false;
    }

    return doc
        .array(doc.field(field_node, "loads"),
               config.output_count,
               config.output_count,
               [&](unsigned load_index, const Node& node) {
                 if (!doc.fields(node,
                                 {"rail", "mv", "unitMa", "unitsMilli", "channels", "bare", "direct", "supply"})) {
                   return false;
                 }

                 auto& load         = power.loads[load_index];
                 const auto* bare   = doc.field(node, "bare");
                 const auto* direct = doc.field(node, "direct");

                 if (!bare || !direct || bare->kind != Kind::Boolean || direct->kind != Kind::Boolean) {
                   return false;
                 }

                 if (const auto* supply = doc.field(node, "supply"); supply && !integer(supply, load.supply)) {
                   return false;
                 }

                 load.bare   = bare->number != 0;
                 load.direct = direct->number != 0;

                 return enumeration(doc.field(node, "rail"), rails, load.rail) &&
                        integer(doc.field(node, "mv"), load.mv) && integer(doc.field(node, "unitMa"), load.unit_ma) &&
                        integer(doc.field(node, "unitsMilli"), load.units_milli) &&
                        integer(doc.field(node, "channels"), load.channels);
               });
  }
} // namespace

namespace pled {
  struct ConfigParser::Scratch {
    Document document;
  };

  ConfigParser::ConfigParser()
      : scratch_(new (std::nothrow) Scratch) {}

  ConfigParser::~ConfigParser() = default;

  std::optional<Error> ConfigParser::parse(std::string_view bytes, Resources resources, Configuration& destination) {
    if (!this->scratch_ || bytes.starts_with("\xEF\xBB\xBF") || bytes.empty() || bytes.size() > max_bytes ||
        bytes.find('\0') != std::string_view::npos) {
      return Error{"input_limit"};
    }

    auto& doc = this->scratch_->document;
    doc.reset();

    if (!Json::sax_parse(bytes.begin(), bytes.end(), &doc)) {
      return Error{"invalid_json"};
    }

    const Node& root = doc.root();
    unsigned version{};

    if (!doc.fields(root, {"version", "brightness", "outputs", "regions", "power", "timeZone", "globalSchedule"}) ||
        !integer(doc.field(root, "version"), version) || version != 1 ||
        !integer(doc.field(root, "brightness"), destination.brightness)) {
      return Error{"invalid_schema"};
    }

    destination.zone            = 0;
    destination.global_schedule = {ScheduleMode::Device};

    if (const auto* zone = doc.field(root, "timeZone")) {
      const auto id = find_zone(zone->text);

      if (zone->kind != Kind::Text || !id) {
        return Error{"invalid_time_zone"};
      }

      destination.zone = *id;
    }

    if (!schedule(doc, doc.field(root, "globalSchedule"), destination.global_schedule, true)) {
      return Error{"invalid_schedule"};
    }

    destination.output_count = 0;
    destination.region_count = 0;

    if (!doc.array(doc.field(root, "outputs"), 0, max_outputs, [&](unsigned output_index, const Node& node) {
          destination.outputs[output_index] = Output{};

          if (!output(doc, node, destination.outputs[output_index])) {
            return false;
          }

          ++destination.output_count;

          return true;
        })) {
      return Error{"invalid_output", destination.output_count};
    }

    if (!doc.array(doc.field(root, "regions"), 0, max_regions, [&](unsigned region_index, const Node& node) {
          auto& region           = destination.regions[region_index];
          region                 = {};
          const auto* individual = doc.field(node, "individual");

          if (!doc.fields(node, {"output", "first", "count", "individual", "effect"}) || !individual ||
              individual->kind != Kind::Boolean || !integer(doc.field(node, "output"), region.output) ||
              !integer(doc.field(node, "first"), region.first) || !integer(doc.field(node, "count"), region.count) ||
              !effect(doc, doc.field(node, "effect"), region.effect)) {
            return false;
          }

          region.individual = individual->number != 0;
          ++destination.region_count;

          return true;
        })) {
      return Error{"invalid_region", destination.region_count};
    }

    if (const auto error = validate(destination, resources)) {
      return error;
    }

    if (const auto* field_node = doc.field(root, "power")) {
      Power power;

      if (!power_model(doc, *field_node, destination, power)) {
        return Error{"invalid_power"};
      }

      return validate_power(destination, power);
    }

    return std::nullopt;
  }
} // namespace pled
