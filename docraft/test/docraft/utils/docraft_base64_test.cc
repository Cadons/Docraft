#include <gtest/gtest.h>

#include <string>

#include "docraft/exception/docraft_exceptions.h"
#include "docraft/utils/docraft_base64.h"

namespace {
    std::string decode_to_string(const std::string &in) {
        const auto out = docraft::utils::decode_base64(in);
        return {out.begin(), out.end()};
    }
} // namespace

TEST(DocraftBase64Test, DecodesRfc4648Vectors) {
    EXPECT_EQ(decode_to_string(""), "");
    EXPECT_EQ(decode_to_string("Zg=="), "f");
    EXPECT_EQ(decode_to_string("Zm8="), "fo");
    EXPECT_EQ(decode_to_string("Zm9v"), "foo");
    EXPECT_EQ(decode_to_string("Zm9vYg=="), "foob");
    EXPECT_EQ(decode_to_string("Zm9vYmE="), "fooba");
    EXPECT_EQ(decode_to_string("Zm9vYmFy"), "foobar");
}

TEST(DocraftBase64Test, DecodesPaddedInputFromIssue) {
    EXPECT_EQ(decode_to_string("TWE="), "Ma");
    EXPECT_EQ(decode_to_string("TQ=="), "M");
}

TEST(DocraftBase64Test, IgnoresWhitespace) {
    EXPECT_EQ(decode_to_string("Zm9v\r\nYmE=\t"), "fooba");
    EXPECT_EQ(decode_to_string("Zg= ="), "f");
}

TEST(DocraftBase64Test, RejectsMalformedPadding) {
    for (const char *bad : {"A=========", "Zg=a", "=Zg=", "Z===", "Zg==Zg==", "====", "=", "Zg=", "Zg", "Zm9vZg=",
                            "Zm9v=", "Zm9vZg==A", "Zm9vZg===", "Zg=\0=", "Zg$="}) {
        EXPECT_THROW(docraft::utils::decode_base64(bad), docraft::exception::InvalidInputException) << bad;
    }
}
