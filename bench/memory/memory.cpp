#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
using namespace std;

struct User { string name, mail; uint8_t age; bool admin; };

int main(int argc, char **argv) {
    long n = 1000000;
    size_t result = 0;
    string want = argc > 1 ? argv[1] : "";
    if (want == "ints") {
        vector<long> all;
        for (long i = 0; i < n; i++) all.push_back(i);
        result = all.size();
    } else if (want == "texts") {
        vector<string> all;
        for (long i = 0; i < n; i++) all.push_back("u" + to_string(i));
        result = all.size();
    } else if (want == "users") {
        vector<User> all;
        for (long i = 0; i < n; i++) {
            string name = "u" + to_string(i);
            all.push_back({name, name + "@mail.example", 3, false});
        }
        result = all.size();
    } else if (want == "map") {
        unordered_map<long, long> all;
        for (long i = 0; i < n; i++) all[i * 7] = i;
        result = all.size();
    } else if (want == "textmap") {
        unordered_map<string, long> all;
        for (long i = 0; i < n; i++) all["u" + to_string(i)] = i;
        result = all.size();
    } else if (want == "set") {
        unordered_set<long> all;
        for (long i = 0; i < n; i++) all.insert(i);
        result = all.size();
    } else if (want == "smallmaps") {
        vector<unordered_map<string, long>> all;
        for (long i = 0; i < n / 5; i++) {
            unordered_map<string, long> one;
            one["a"] = i;
            one["b"] = i;
            all.push_back(move(one));
        }
        result = all.size();
    } else if (want == "boxes") {
        vector<unique_ptr<long>> all;
        for (long i = 0; i < n; i++) all.push_back(make_unique<long>(i));
        result = all.size();
    } else if (want == "file") {
        ifstream file(argv[2], ios::binary | ios::ate);
        string text(file.tellg(), 0);
        file.seekg(0);
        file.read(text.data(), text.size());
        string_view rest = text;
        while (!rest.empty()) {
            size_t end = min(rest.find('\n'), rest.size());
            result += end;
            rest.remove_prefix(min(end + 1, rest.size()));
        }
    }
    printf("%zu\n", result);
}
