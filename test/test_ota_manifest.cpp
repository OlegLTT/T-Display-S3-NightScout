#include "ota_manifest.h"
#include <cstdio>
#include <cstring>
#define CHECK(expression) do { if (!(expression)) { std::printf("FAIL line %d: %s\n", __LINE__, #expression); return 1; } } while (0)

int main(int argc, char** argv) {
    const char* cases[] = {
        "{\"schema\":1}", "{\"schema\":1}\n", "\r\n\t {\"schema\":1} \t\r\n",
        "\xEF\xBB\xBF{\"schema\":1}\r\n", " \xEF\xBB\xBF\t{\"schema\":1} "
    };
    for (const char* body : cases) {
        const auto doc = ota_manifest::document(body, std::strlen(body));
        CHECK(doc);
        CHECK(doc.size == std::strlen("{\"schema\":1}"));
        CHECK(std::memcmp(doc.data, "{\"schema\":1}", doc.size) == 0);
    }
    const char* invalid[] = {"", " \r\n", "\xEF\xBB\xBF", "<html>error</html>", "[]", "{\"schema\":1", "{}trailing"};
    for (const char* body : invalid) CHECK(!ota_manifest::document(body, std::strlen(body)));
    CHECK(!ota_manifest::document(nullptr, 0));
    // Exercise the real packaged feeds, plus the exact trailing-LF/CRLF regression.
    for (int i = 1; i < argc; ++i) {
        FILE* file = std::fopen(argv[i], "rb"); CHECK(file);
        char body[2048]; const size_t size = std::fread(body, 1, sizeof(body), file); std::fclose(file);
        CHECK(size && size < sizeof(body));
        const auto original = ota_manifest::document(body, size); CHECK(original);
        char wrapped[2056];
        std::memcpy(wrapped, "\xEF\xBB\xBF\r\n", 5);
        std::memcpy(wrapped + 5, body, size);
        std::memcpy(wrapped + 5 + size, "\r\n ", 3);
        const auto doc = ota_manifest::document(wrapped, size + 8); CHECK(doc);
        CHECK(doc.size == original.size);
        CHECK(!std::memcmp(doc.data, original.data, doc.size));
    }
    std::puts("PASS: OTA JSON boundaries for compact/LF/CRLF/BOM documents, invalid data and packaged feeds");
}
