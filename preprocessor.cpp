
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

using namespace std;
using filesystem::path;

path operator""_p(const char* data, std::size_t sz) {
    return path(data, data + sz);
}

namespace {
    const std::regex INCLUDE_QUOTED_REGEX(R"regex_delim(\s*#\s*include\s*"([^"]*)"\s*)regex_delim");
    const std::regex INCLUDE_ANGLED_REGEX(R"regex_delim(\s*#\s*include\s*<([^>]*)>\s*)regex_delim");
}

bool ProcessFileContent(
    ifstream& current_infile,
    ofstream& current_outfile,
    const path& current_file_path,
    const vector<path>& include_directories)
{
    string line;
    smatch match_results;
    size_t current_line_number = 0; 

    while (getline(current_infile, line)) {
        current_line_number++; 

        if (regex_match(line, match_results, INCLUDE_QUOTED_REGEX)) {
            path include_filename = match_results[1].str();
            path found_include_path;
            bool found = false;

            ifstream included_file_stream; 

            path search_candidate = current_file_path.parent_path() / include_filename;
            included_file_stream.open(search_candidate);
            if (included_file_stream.is_open()) {
                found_include_path = search_candidate;
                found = true;
            } else {
                for (const auto& dir : include_directories) {
                    search_candidate = dir / include_filename;
                    included_file_stream.open(search_candidate); 
                    if (included_file_stream.is_open()) {
                        found_include_path = search_candidate;
                        found = true;
                        break;
                    }
                }
            }

            if (!found) {
                cout << "unknown include file " << include_filename.string()
                     << " at file " << current_file_path.string()
                     << " at line " << current_line_number << endl; 
                return false;
            } else {
                if (!ProcessFileContent(included_file_stream, current_outfile,
                                        found_include_path,
                                        include_directories)) {
                    return false;
                }
            }
        }
        else if (regex_match(line, match_results, INCLUDE_ANGLED_REGEX)) {
            path include_filename = match_results[1].str();
            path found_include_path;
            bool found = false;

            ifstream included_file_stream; 

            for (const auto& dir : include_directories) {
                path search_candidate = dir / include_filename;
                included_file_stream.open(search_candidate); 
                if (included_file_stream.is_open()) {
                    found_include_path = search_candidate;
                    found = true;
                    break;
                }
            }

            if (!found) {
                cout << "unknown include file " << include_filename.string()
                     << " at file " << current_file_path.string()
                     << " at line " << current_line_number << endl; 
                return false;
            } else {
                if (!ProcessFileContent(included_file_stream, current_outfile,
                                        found_include_path,
                                        include_directories)) {
                    return false;
                }
            }
        }
        else {
            current_outfile << line << endl;
        }
    }

    return true;
}


bool Preprocess(const path& in_file, const path& out_file, const vector<path>& include_directories) {
    ifstream infile(in_file);
    if (!infile.is_open()) {
        return false;
    }

    ofstream outfile(out_file);
    if (!outfile.is_open()) {
        return false;
    }


    bool success = ProcessFileContent(infile, outfile, in_file, include_directories);

    return success;
}

string GetFileContents(string file) {
    ifstream stream(file);
    if (!stream.is_open()) {
        return "";
    }
    return {(istreambuf_iterator<char>(stream)), istreambuf_iterator<char>()};
}

void Test() {
    error_code err;
    filesystem::remove_all("sources"_p, err);
    filesystem::create_directories("sources"_p / "include2"_p / "lib"_p, err);
    filesystem::create_directories("sources"_p / "include1"_p, err);
    filesystem::create_directories("sources"_p / "dir1"_p / "subdir"_p, err);

    {
        ofstream file("sources/a.cpp");
        file << "// this comment before include\n"
                "#include \"dir1/b.h\"\n"
                "// text between b.h and c.h\n"
                "#include \"dir1/d.h\"\n"
                "\n"
                "int SayHello() {\n"
                "    cout << \"hello, world!\" << endl;\n"
                "#   include<dummy.txt>\n"
                "}\n"s;
    }
    {
        ofstream file("sources/dir1/b.h");
        file << "// text from b.h before include\n"
                "#include \"subdir/c.h\"\n"
                "// text from b.h after include\n"s;
    }
    {
        ofstream file("sources/dir1/subdir/c.h");
        file << "// text from c.h before include\n"
                "#include <std1.h>\n"
                "// text from c.h after include\n"s;
    }
    {
        ofstream file("sources/dir1/d.h");
        file << "// text from d.h before include\n"
                "#include \"lib/std2.h\"\n"
                "// text from d.h after include\n"s;
    }
    {
        ofstream file("sources/include1/std1.h");
        file << "// std1\n"s;
    }
    {
        ofstream file("sources/include2/lib/std2.h");
        file << "// std2\n"s;
    }

    assert((!Preprocess("sources"_p / "a.cpp"_p, "sources"_p / "a.in"_p,
                                  {"sources"_p / "include1"_p,"sources"_p / "include2"_p})));

    ostringstream test_out;
    test_out << "// this comment before include\n"
                "// text from b.h before include\n"
                "// text from c.h before include\n"
                "// std1\n"
                "// text from c.h after include\n"
                "// text from b.h after include\n"
                "// text between b.h and c.h\n"
                "// text from d.h before include\n"
                "// std2\n"
                "// text from d.h after include\n"
                "\n"
                "int SayHello() {\n"
                "    cout << \"hello, world!\" << endl;\n"s;

    assert(GetFileContents("sources/a.in"s) == test_out.str());

    {
        ofstream file("sources/good.cpp");
        file << "// Start good.cpp\n"
                "#include \"dir1/b.h\"\n"
                "// End good.cpp\n"s;
    }
    vector<path> good_include_dirs = {"sources"_p / "include1"_p, "sources"_p / "include2"_p, "sources"_p / "dir1"_p};
    assert(Preprocess("sources"_p / "good.cpp"_p, "sources"_p / "good.out"_p, good_include_dirs));

    ostringstream test3_expected_out;
    test3_expected_out << "// Start good.cpp\n"
                          "// text from b.h before include\n"
                          "// text from c.h before include\n"
                          "// std1\n"
                          "// text from c.h after include\n"
                          "// text from b.h after include\n"
                          "// End good.cpp\n"s;

    assert(GetFileContents("sources/good.out"s) == test3_expected_out.str());

    {
        ofstream file("sources/whitespace.cpp");
        file << "  // Comment\n"
                "   #   include     \"dir1/subdir/c.h\"  \t \n"
                "\t#include<std1.h>\n"
                "// End whitespace.cpp\n"s;
    }
    vector<path> whitespace_include_dirs = {"sources"_p / "include1"_p, "sources"_p / "dir1"_p};
    assert(Preprocess("sources"_p / "whitespace.cpp"_p, "sources"_p / "whitespace.out"_p, whitespace_include_dirs));

    ostringstream test4_expected_out;
    test4_expected_out << "  // Comment\n"
                          "// text from c.h before include\n"
                          "// std1\n"
                          "// text from c.h after include\n"
                          "// std1\n"
                          "// End whitespace.cpp\n"s;
    assert(GetFileContents("sources/whitespace.out"s) == test4_expected_out.str());

    {
        ofstream file("sources/empty.cpp");
    }
    assert(Preprocess("sources"_p / "empty.cpp"_p, "sources"_p / "empty.out"_p, {}));
    assert(GetFileContents("sources/empty.out"s).empty());

    {
        ofstream file("sources/only_include.cpp");
        file << "#include \"non_existent_file.h\"\n"
                "// Some text after include\n"s;
    }
    assert(!Preprocess("sources"_p / "only_include.cpp"_p, "sources"_p / "only_include.out"_p, {}));
    assert(GetFileContents("sources/only_include.out"s).empty());

    {
        ofstream file("sources/line_test.cpp");
        file << "Line 1\n"
                "Line 2\n"
                "#include \"missing.h\"\n"
                "Line 4\n"s;
    }
    stringstream buffer;
    streambuf* old_cout = cout.rdbuf(buffer.rdbuf());

    assert(!Preprocess("sources"_p / "line_test.cpp"_p, "sources"_p / "line_test.out"_p, {}));

    cout.rdbuf(old_cout);

    string error_message = buffer.str();
    assert(error_message.find("unknown include file missing.h at file sources/line_test.cpp at line 3") != string::npos);
    assert(GetFileContents("sources/line_test.out"s) == "Line 1\nLine 2\n");
}

int main() {
    Test();
    cout << "All tests passed!" << endl;
    return 0;
}
