#include <cstddef>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "http.hpp"

namespace {
  TEST(Http, RejectsCrossOriginAmbiguityAndOversizedRequests) {
    pled::Request request;
    const std::string
        start  = "POST /api/v1/apply HTTP/1.1\r\nHost: 10.0.0.1\r\nX-PLED: 1\r\nContent-Type: application/json\r\n";
    auto parse = [&](const std::string& end) { return pled::parse_headers(start + end + "\r\n", "10.0.0.1", request); };
    EXPECT_EQ(parse("Content-Length: 12\r\n"), 200u);
    EXPECT_EQ(parse("Content-Length: 12\r\nContent-Length: 12\r\n"), 400u);
    EXPECT_EQ(parse("Content-Length: 1\r\nOrigin: http://other\r\n"), 403u);
    EXPECT_EQ(parse("Content-Length: 1234567890123456789012345\r\n"), 413u);
    EXPECT_EQ(parse("Transfer-Encoding: chunked\r\n"), 400u);
    EXPECT_EQ(parse(""), 411u);
  }

  TEST(Http, NegotiatesIdentityAndGzip) {
    pled::Request request;
    auto parse = [&](const std::string& value) {
      return pled::parse_headers("GET / HTTP/1.1\r\nHost: 10.0.0.1\r\nAccept-Encoding: " + value + "\r\n\r\n",
                                 "10.0.0.1",
                                 request);
    };

    EXPECT_EQ(parse("br, gzip"), 200u);
    EXPECT_TRUE(request.gzip);
    EXPECT_EQ(parse("gzip;q=0, *;q=0"), 200u);
    EXPECT_FALSE(request.identity);
    EXPECT_FALSE(request.gzip);
    EXPECT_EQ(parse("gzip;q=0.5, identity;q=1"), 200u);
    EXPECT_FALSE(request.gzip);
  }
} // namespace

TEST(Http, EverySplitDeliversExactlyOneCompleteBody) {
  const std::string header = "POST /api/v1/apply HTTP/1.1\r\nHost: 10.0.0.1\r\nX-PLED: 1\r\nContent-Type: "
                             "application/json\r\nContent-Length: 4\r\n\r\n";
  const std::string data   = header + "1234";
  pled::HttpInput input;

  for (std::size_t split = 0; split < data.size(); ++split) {
    input.reset();
    EXPECT_EQ(input.feed(std::string_view(data).substr(0, split), "10.0.0.1"), 0u);
    EXPECT_EQ(input.feed(std::string_view(data).substr(split), "10.0.0.1"), 200u);
    EXPECT_EQ(input.body(), "1234");
    EXPECT_EQ(input.feed("x", "10.0.0.1"), 400u);
  }

  input.reset();
  EXPECT_EQ(input.feed(std::string(pled::max_headers + 1, 'x'), "10.0.0.1"), 431u);
}
