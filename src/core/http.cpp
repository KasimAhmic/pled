#include "http.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <span>
#include <string_view>
#include <system_error>

#include "config_parser.hpp"

namespace {
  std::string_view trim(std::string_view value) {
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) {
      value.remove_prefix(1);
    }

    while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) {
      value.remove_suffix(1);
    }

    return value;
  }

  bool same(std::string_view left, std::string_view right) {
    return std::ranges::equal(left, right, [](char left_char, char right_char) {
      return (left_char >= 'A' && left_char <= 'Z' ? left_char + 32 : left_char) ==
             (right_char >= 'A' && right_char <= 'Z' ? right_char + 32 : right_char);
    });
  }

  bool encodings(std::string_view value, pled::Request& request) {
    int gzip = -1, identity = -1, wildcard = -1;

    while (!value.empty()) {
      const auto comma  = value.find(',');
      const auto token  = trim(value.substr(0, comma));
      const auto split  = token.find(';');
      const auto coding = trim(token.substr(0, split));
      int weight        = 1000;

      if (split != std::string_view::npos) {
        const auto parameter = trim(token.substr(split + 1));

        if (!parameter.starts_with("q=")) {
          return false;
        }

        auto quality_value = parameter.substr(2);

        if (quality_value.empty() || (quality_value.front() != '0' && quality_value.front() != '1') ||
            quality_value.size() > 5) {
          return false;
        }

        weight = (quality_value.front() - '0') * 1000;

        if (quality_value.size() > 1 && quality_value[1] != '.') {
          return false;
        }

        int multiplier = 100;

        for (std::size_t digit_index = 2; digit_index < quality_value.size(); ++digit_index) {
          if (quality_value[digit_index] < '0' || quality_value[digit_index] > '9') {
            return false;
          }

          weight += (quality_value[digit_index] - '0') * multiplier;
          multiplier /= 10;
        }

        if (weight > 1000) {
          return false;
        }
      }

      if (same(coding, "gzip")) {
        gzip = weight;
      } else if (same(coding, "identity")) {
        identity = weight;
      } else if (coding == "*") {
        wildcard = weight;
      }

      if (comma == std::string_view::npos) {
        break;
      }

      value.remove_prefix(comma + 1);
    }

    request.identity         = identity >= 0 ? identity > 0 : wildcard != 0;
    const int effective_gzip = gzip >= 0 ? gzip : wildcard;
    request.gzip             = effective_gzip > 0 && (!request.identity || effective_gzip >= identity);

    return true;
  }
} // namespace

unsigned pled::parse_headers(std::string_view header, std::string_view local_host, Request& request) {
  request = {};

  if (header.size() > max_headers) {
    return 431;
  }

  if (!header.ends_with("\r\n\r\n")) {
    return 400;
  }

  const auto eol   = header.find("\r\n");
  const auto line  = header.substr(0, eol);
  const auto first = line.find(' ');
  const auto last  = line.rfind(' ');

  if (first == std::string_view::npos || first == last || line.substr(last + 1) != "HTTP/1.1") {
    return 400;
  }

  const auto path = line.substr(first + 1, last - first - 1);
  constexpr std::array<std::string_view, 7>
      paths{"/", "/style.css", "/script.js", "/api/v1/capabilities", "/api/v1/config", "/api/v1/apply", "/api/v1/save"};
  const auto found = std::ranges::find(paths, path == "/index.html" ? "/" : path);

  if (found == paths.end()) {
    return 404;
  }

  request.route       = static_cast<Route>(found - paths.begin());
  const bool mutation = request.route == Route::Apply || request.route == Route::Save;

  if (line.substr(0, first) != (mutation ? "POST" : "GET")) {
    return 405;
  }

  header.remove_prefix(eol + 2);
  bool host = false, origin = false, length = false, json = false, intent = false, encoding = false;
  unsigned count = 0;

  while (header != "\r\n") {
    if (++count > 32) {
      return 431;
    }

    const auto end = header.find("\r\n");

    if (end == std::string_view::npos) {
      return 400;
    }

    const auto field = header.substr(0, end);
    header.remove_prefix(end + 2);
    const auto colon = field.find(':');

    if (colon == std::string_view::npos || colon == 0) {
      return 400;
    }

    const auto name  = field.substr(0, colon);
    const auto value = trim(field.substr(colon + 1));

    if (!std::ranges::all_of(name,
                             [](char character) {
                               return (character >= 'A' && character <= 'Z') ||
                                      (character >= 'a' && character <= 'z') ||
                                      (character >= '0' && character <= '9') || character == '-';
                             }) ||
        !std::ranges::all_of(value, [](unsigned char character) { return character >= 32 && character < 127; })) {
      return 400;
    }

    const auto is_host = [&](std::string_view host) {
      return !local_host.empty() &&
             (host == local_host || (host.ends_with(":80") && host.substr(0, host.size() - 3) == local_host));
    };

    if (same(name, "Host")) {
      if (host || !is_host(value)) {
        return 403;
      }

      host = true;
    } else if (same(name, "Origin")) {
      if (origin || !value.starts_with("http://") || !is_host(value.substr(7))) {
        return 403;
      }

      origin = true;
    } else if (same(name, "Content-Length")) {
      if (length || value.empty()) {
        return 400;
      }

      length            = true;
      const auto parsed = std::from_chars(value.data(), value.data() + value.size(), request.length);

      if (parsed.ec == std::errc::result_out_of_range || request.length > ConfigParser::max_bytes) {
        return 413;
      }

      if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
        return 400;
      }
    } else if (same(name, "Transfer-Encoding") || same(name, "Expect") || same(name, "Content-Encoding")) {
      return 400;
    } else if (same(name, "Content-Type")) {
      if (json || !same(value, "application/json")) {
        return 415;
      }

      json = true;
    } else if (same(name, "X-PLED")) {
      if (intent || value != "1") {
        return 403;
      }

      intent = true;
    } else if (same(name, "Accept-Encoding")) {
      if (encoding || !encodings(value, request)) {
        return 400;
      }

      encoding = true;
    }
  }

  if (!host) {
    return 400;
  }

  if (mutation && !intent) {
    return 403;
  }

  if (mutation && !json) {
    return 415;
  }

  if (mutation && (!length || !request.length)) {
    return 411;
  }

  if (!mutation && request.length) {
    return 400;
  }

  return 200;
}

void pled::HttpInput::reset() {
  this->headers_ = true;
  this->used_    = 0;
  this->request  = {};
}

unsigned pled::HttpInput::feed(std::string_view fragment, std::string_view host) {
  while (this->headers_ && !fragment.empty()) {
    if (this->used_ == max_headers) {
      return 431;
    }

    this->bytes[this->used_++] = fragment.front();
    fragment.remove_prefix(1);

    if (this->body().ends_with("\r\n\r\n")) {
      const auto status = parse_headers(this->body(), host, this->request);

      if (status != 200) {
        return status;
      }

      this->headers_ = false;
      this->used_    = 0;
    }
  }

  if (this->headers_) {
    return 0;
  }

  if (fragment.size() > this->request.length - this->used_) {
    return 400;
  }

  std::ranges::copy(fragment, std::span(this->bytes).subspan(this->used_).begin());
  this->used_ += fragment.size();

  return this->used_ == this->request.length ? 200 : 0;
}
