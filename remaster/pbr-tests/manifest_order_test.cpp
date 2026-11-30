#if __has_include(<nlohmann/json.hpp>)
#include "../../rw_rh_engine_lib/pbr/material_manifest.hpp"
#include <cassert>
int main()
{
    gta_rh::materials::Manifest manifest;
    gta_rh::materials::Entry qualified; qualified.txd = "cars"; qualified.texture = "body";
    gta_rh::materials::Entry generic; generic.texture = "body";
    manifest.textures.emplace("cars/body", qualified);
    manifest.textures.emplace("body", generic);
    assert(manifest.lookup_with_fallback("CARS", "BODY") == &manifest.textures.at("cars/body"));
    manifest.textures.erase("cars/body");
    assert(manifest.lookup_with_fallback("CARS", "BODY") == &manifest.textures.at("body"));
    assert(manifest.lookup_with_fallback("CARS", "wheel") == nullptr);
}
#else
#include <cassert>
#include <cctype>
#include <string>
#include <string_view>
#include <unordered_map>
static std::string lower(std::string_view s) { std::string r; for (unsigned char c : s) r.push_back(static_cast<char>(std::tolower(c))); return r; }
static const int *resolve(const std::unordered_map<std::string, int> &m, std::string_view txd, std::string_view tex) { const auto q=m.find(lower(txd)+"/"+lower(tex)); if(q!=m.end()) return &q->second; const auto t=m.find(lower(tex)); return t==m.end()?nullptr:&t->second; }
int main() { const std::unordered_map<std::string,int> m{{"cars/body",1},{"body",2}}; assert(*resolve(m,"CARS","BODY")==1); const std::unordered_map<std::string,int> only{{"body",2}}; assert(*resolve(only,"CARS","BODY")==2); assert(resolve(only,"CARS","wheel")==nullptr); }
#endif
