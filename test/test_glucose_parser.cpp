// Exercise the production field conversions with an Entry adapter, without networking.
#include "nightscout_data.h"
#include "nightscout_alarm_state.h"
#include "glucose_display.h"
#include <ctype.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using std::isfinite;
namespace su { const char* SH(const char* text) { return text; } }
using su::SH;
namespace gson {
enum class Type { Missing, Int, Float, String, Object, Null };
struct Value { Type type=Type::Missing; const char* text=""; };
struct Text { const char* text; size_t length() const { return std::strlen(text); } };
struct Entry {
    Value atom, mgdl, scaled, absolute, elapsed;
    static Entry number(const char* text) { Entry e; e.atom={Type::Float,text}; return e; }
    static Entry string(const char* text) { Entry e; e.atom={Type::String,text}; return e; }
    static Entry null() { Entry e; e.atom={Type::Null,"null"}; return e; }
    static Entry object(Entry raw, Entry ready, const char* minutes=nullptr) {
        Entry e; e.atom={Type::Object,""}; e.mgdl=raw.atom; e.scaled=ready.atom;
        if (minutes) { e.absolute={Type::Float,"90"}; e.elapsed={Type::String,minutes}; }
        return e;
    }
    explicit operator bool() const { return atom.type!=Type::Missing; }
    bool is(Type expected) const { return atom.type==expected; }
    Text value() const { return {atom.text}; }
    Entry get(const char* key) const {
        Entry e;
        if (!std::strcmp(key,"mgdl")) e.atom=mgdl;
        else if (!std::strcmp(key,"scaled")) e.atom=scaled;
        else if (!std::strcmp(key,"absolute")) e.atom=absolute;
        else if (!std::strcmp(key,"elapsedMins")) e.atom=elapsed;
        return e;
    }
    void toStr(char* out, size_t capacity) const {
        if (capacity) { std::strncpy(out,atom.text,capacity-1); out[capacity-1]=0; }
    }
};
}
#include "production.inc"
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d\n", __LINE__); return 1; } } while (0)
bool near(float a, float b) { return std::fabs(a-b)<0.00001f; }
int main() {
    using E=gson::Entry;
    NightscoutData data;
    parseGlucose(E::object(E::number("84"),E::string("4.64")),data);
    CHECK(near(data.sgv_mmol,ns_alarm::mgdl_to_mmol(84)) && data.sgv_display_mmol==4.6f);
    parseGlucose(E::object(E::string("77"),E::number("4.25")),data);
    CHECK(data.sgv_display_mmol==4.3f);
    parseGlucose(E::object(E::number("79"),E::string("4.35")),data);
    CHECK(data.sgv_display_mmol==4.4f);
    parseGlucose(E::object(E::number("84"),E::number("84")),data);
    CHECK(near(data.sgv_mmol,ns_alarm::mgdl_to_mmol(84)) && !isfinite(data.sgv_display_mmol));
    const E invalids[]={E{},E::null(),E::string("bad"),E::string("84mg"),E::number("1e99"),E::number("-1")};
    for (auto invalid : invalids) {
        parseGlucose(E::object(invalid,E::string("4.6")),data);
        CHECK(data.sgv_mmol==4.6f && data.sgv_display_mmol==4.6f);
        parseGlucose(E::object(E::number("84"),invalid),data);
        CHECK(near(data.sgv_mmol,ns_alarm::mgdl_to_mmol(84)) && !isfinite(data.sgv_display_mmol));
    }
    parseGlucose(E::object(E::null(),E::null()),data);
    CHECK(!isfinite(data.sgv_mmol) && !isfinite(data.sgv_display_mmol));
    // Glucose restoration must keep ready delta semantics and unit conversion.
    const char* intervals[]={"1","5","10","15","unknown"};
    for (auto minutes : intervals) {
        CHECK(near(parseDelta(E::object(E::number("9"),E::string("0.5"),minutes)),ns_alarm::mgdl_to_mmol(9)));
    }
    CHECK(parseDelta(E::object(E{},E::string("-0.5")))==-0.5f);
    CHECK(near(parseDelta(E::object(E::number("-9"),E::string("-0.4"))),ns_alarm::mgdl_to_mmol(-9)));
    CHECK(parseDelta(E::object(E::number("0"),E::string("0.5")))==0);
    CHECK(!isfinite(parseDelta(E::object(E::null(),E::string("bad")))));
    std::puts("PASS: production glucose parsing, native mmol precision, decimal rounding, invalid/missing fields, mg/dL fallback and unchanged delta");
}
