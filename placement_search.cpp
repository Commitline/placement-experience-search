#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

// Cross-platform socket headers for the lightweight local HTTP server
#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #pragma comment(lib, "ws2_32.lib")
  using SocketType = SOCKET;
  constexpr SocketType INVALID_SOCK = INVALID_SOCKET;
  inline void closeSocket(SocketType s) { closesocket(s); }
#else
  #include <netinet/in.h>
  #include <sys/socket.h>
  #include <unistd.h>
  using SocketType = int;
  constexpr SocketType INVALID_SOCK = -1;
  inline void closeSocket(SocketType s) { close(s); }
#endif

// ==============================================================================
// SECTION 1: STRING & ENCODING UTILITIES
// ==============================================================================

std::string toLower(const std::string& input) {
    std::string out = input;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

// Decodes URL query/form parameters (e.g., "Technical+Interview" -> "Technical Interview")
std::string urlDecode(const std::string& encoded) {
    std::string result;
    result.reserve(encoded.size());
    for (size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == '+') {
            result.push_back(' ');
        } else if (encoded[i] == '%' && i + 2 < encoded.size()) {
            std::string hex = encoded.substr(i + 1, 2);
            char* endPtr = nullptr;
            long val = std::strtol(hex.c_str(), &endPtr, 16);
            if (endPtr == hex.c_str() + 2) {
                result.push_back(static_cast<char>(val));
                i += 2;
            } else {
                result.push_back(encoded[i]);
            }
        } else {
            result.push_back(encoded[i]);
        }
    }
    return result;
}

// Parses "key1=val1&key2=val2" into an STL unordered_map
std::unordered_map<std::string, std::string> parseUrlEncoded(const std::string& query) {
    std::unordered_map<std::string, std::string> params;
    std::stringstream ss(query);
    std::string pair;
    while (std::getline(ss, pair, '&')) {
        size_t eqPos = pair.find('=');
        if (eqPos != std::string::npos) {
            std::string key = urlDecode(pair.substr(0, eqPos));
            std::string val = urlDecode(pair.substr(eqPos + 1));
            params[key] = val;
        }
    }
    return params;
}

// Escapes special characters so C++ strings serialize safely into JSON
std::string escapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

// Escapes newlines and pipe delimiters for flat-file persistence
std::string encodeField(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') continue;
        else if (c == '|') out += "\\p";
        else out.push_back(c);
    }
    return out;
}

std::string decodeField(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char next = s[i + 1];
            if (next == 'n') { out.push_back('\n'); ++i; }
            else if (next == 'p') { out.push_back('|'); ++i; }
            else if (next == '\\') { out.push_back('\\'); ++i; }
            else out.push_back(s[i]);
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}


// ==============================================================================
// SECTION 2: DATA MODEL & REPOSITORY CLASS (OOP + STL + FILE PERSISTENCE)
// ==============================================================================

struct Experience {
    int id = 0;
    std::string company;
    std::string role;
    std::string roundType;
    double minCgpa = 0.0;
    std::string branch;
    std::string questions;
    std::string prepTips;
    std::string sourceFile;
};

class PlacementDatabase {
private:
    std::vector<Experience> records;
    // Hash-map index mapping lowercase company name -> list of vector indices
    std::unordered_map<std::string, std::vector<size_t>> companyIndex;
    std::string storagePath;

    void rebuildIndex() {
        companyIndex.clear();
        for (size_t i = 0; i < records.size(); ++i) {
            companyIndex[toLower(records[i].company)].push_back(i);
        }
    }

    void saveToDisk() const {
        std::ofstream out(storagePath);
        if (!out.is_open()) return;
        for (const auto& exp : records) {
            out << exp.id << "|"
                << encodeField(exp.company) << "|"
                << encodeField(exp.role) << "|"
                << encodeField(exp.roundType) << "|"
                << exp.minCgpa << "|"
                << encodeField(exp.branch) << "|"
                << encodeField(exp.questions) << "|"
                << encodeField(exp.prepTips) << "|"
                << encodeField(exp.sourceFile) << "\n";
        }
    }

    bool loadFromDisk() {
        std::ifstream in(storagePath);
        if (!in.is_open()) return false;

        records.clear();
        std::string line;
        while (std::getline(in, line)) {
            if (trim(line).empty()) continue;
            std::stringstream ss(line);
            std::string part;
            std::vector<std::string> cols;
            while (std::getline(ss, part, '|')) {
                cols.push_back(part);
            }
            if (cols.size() >= 9) {
                Experience exp;
                exp.id = std::stoi(cols[0]);
                exp.company = decodeField(cols[1]);
                exp.role = decodeField(cols[2]);
                exp.roundType = decodeField(cols[3]);
                exp.minCgpa = std::stod(cols[4]);
                exp.branch = decodeField(cols[5]);
                exp.questions = decodeField(cols[6]);
                exp.prepTips = decodeField(cols[7]);
                exp.sourceFile = decodeField(cols[8]);
                records.push_back(exp);
            }
        }
        rebuildIndex();
        return !records.empty();
    }

    void seedStarterData() {
        records = {
            {
                1, "Visa", "Sophomore Software Engineering Intern", "Online Assessment", 8.0,
                "CSE / IT / ECE",
                "1. Find pairs in an array with a target difference (hashing / sorting).\n"
                "2. String compression and character frequency counting.\n"
                "3. Balanced parentheses validation using a stack.",
                "Focus on clean C++ STL usage (unordered_map, vector, stack), edge cases, and O(N log N) or O(N) time complexity.",
                "Placement_Manual_2026.pdf"
            },
            {
                2, "Visa", "Sophomore Software Engineering Intern", "Technical Interview", 8.0,
                "CSE / IT / ECE",
                "1. Explain OOP pillars (encapsulation, inheritance, polymorphism) with examples.\n"
                "2. Reverse a singly linked list in-place and detect cycles.\n"
                "3. How does a digital payment transaction stay reliable if a network error occurs?",
                "Think out loud step-by-step before writing code. Be clear about fundamentals and ask clarifying questions.",
                "Placement_Manual_2026.pdf"
            },
            {
                3, "Microsoft", "Explore / SWE Intern", "Technical Interview", 8.5,
                "CSE / IT",
                "1. Merge two sorted linked lists in O(1) extra space.\n"
                "2. Level-order traversal of a binary tree using a queue.\n"
                "3. Compare lookup performance between arrays, BSTs, and hash tables.",
                "Write modular helper functions and dry-run your code on small edge-case inputs.",
                "Placement_Manual_2026.pdf"
            },
            {
                4, "Amazon", "SDE Intern", "Online Assessment", 7.5,
                "All Branches",
                "1. Sliding window maximum subarray sum.\n"
                "2. Custom sorting of structs using C++ comparator functions.\n"
                "3. Debugging off-by-one boundary conditions in nested loops.",
                "Break problems into smaller functions and watch out for integer overflow (`long long` in C++).",
                "Placement_Manual_2026.pdf"
            },
            {
                5, "Qualcomm", "Software Engineering Intern", "Technical Interview", 8.0,
                "CSE / ECE",
                "1. Bit manipulation: count set bits and check power of two.\n"
                "2. Difference between stack and heap memory allocation in C/C++.\n"
                "3. Pointer arithmetic and preventing memory leaks / dangling pointers.",
                "Strong C and C++ memory fundamentals stand out here—review pointers, `const`, and `static`.",
                "Placement_Manual_2026.pdf"
            },
            {
                6, "Goldman Sachs", "Summer Analyst (Engineering)", "Online Assessment", 8.0,
                "All Branches",
                "1. Range sum queries using prefix sum arrays.\n"
                "2. Find the second smallest element in an unsorted array in a single pass.\n"
                "3. Basic relational database filtering and aggregation queries.",
                "Read input constraints carefully; O(N^2) nested loops will time out when N = 10^5.",
                "Placement_Manual_2026.pdf"
            },
            {
                7, "Adobe", "Product Intern", "Technical Interview", 8.2,
                "CSE / IT",
                "1. Implement a FIFO queue using two LIFO stacks.\n"
                "2. Search an element in a rotated sorted array using binary search.\n"
                "3. Walk through a project or research paper you studied recently.",
                "Be ready to explain any project or research reading on your resume from first principles.",
                "Placement_Manual_2026.pdf"
            },
            {
                8, "Cisco", "Software Engineer Intern", "HR / Managerial", 7.5,
                "CSE / IT / ECE",
                "1. Describe a time you collaborated in a team or hosted a college event.\n"
                "2. How do you approach learning an unfamiliar tool or codebase?\n"
                "3. Why are you interested in software engineering here?",
                "Structure answers clearly (Situation, Action, Result) and highlight communication skills.",
                "Placement_Manual_2026.pdf"
            }
        };
        rebuildIndex();
        saveToDisk();
    }

public:
    explicit PlacementDatabase(const std::string& filePath = "placement_data.txt")
        : storagePath(filePath) {
        if (!loadFromDisk()) {
            seedStarterData();
        }
    }

    // Multi-criteria search across stored experiences
    std::vector<Experience> search(
        const std::string& companyFilter,
        const std::string& roundFilter,
        const std::string& maxCgpaFilter,
        const std::string& branchFilter,
        const std::string& keywordFilter
    ) const {
        std::string compLow = toLower(trim(companyFilter));
        std::string roundLow = toLower(trim(roundFilter));
        std::string branchLow = toLower(trim(branchFilter));
        std::string kwLow = toLower(trim(keywordFilter));

        bool hasCgpa = false;
        double studentCgpa = 0.0;
        std::string cgpaTrimmed = trim(maxCgpaFilter);
        if (!cgpaTrimmed.empty()) {
            try {
                studentCgpa = std::stod(cgpaTrimmed);
                hasCgpa = true;
            } catch (...) {
                hasCgpa = false;
            }
        }

        // Fast path: if exact company exists in our hash index, start from those indices
        std::vector<size_t> candidateIndices;
        auto exactIt = companyIndex.find(compLow);
        if (!compLow.empty() && exactIt != companyIndex.end()) {
            candidateIndices = exactIt->second;
        } else {
            candidateIndices.reserve(records.size());
            for (size_t i = 0; i < records.size(); ++i) {
                candidateIndices.push_back(i);
            }
        }

        std::vector<Experience> matches;
        for (size_t idx : candidateIndices) {
            const Experience& exp = records[idx];

            if (!compLow.empty() && toLower(exp.company).find(compLow) == std::string::npos) {
                continue;
            }
            if (!roundLow.empty() && roundLow != "all" && toLower(exp.roundType) != roundLow) {
                continue;
            }
            // Student enters their CGPA (e.g. 8.53) -> show roles where minCgpa <= 8.53
            if (hasCgpa && exp.minCgpa > studentCgpa) {
                continue;
            }
            if (!branchLow.empty() && branchLow != "all") {
                std::string expBranchLow = toLower(exp.branch);
                if (expBranchLow.find(branchLow) == std::string::npos &&
                    expBranchLow != "all branches") {
                    continue;
                }
            }
            if (!kwLow.empty()) {
                bool inQuestions = toLower(exp.questions).find(kwLow) != std::string::npos;
                bool inTips = toLower(exp.prepTips).find(kwLow) != std::string::npos;
                bool inRole = toLower(exp.role).find(kwLow) != std::string::npos;
                if (!inQuestions && !inTips && !inRole) {
                    continue;
                }
            }
            matches.push_back(exp);
        }

        // Sort alphabetically by company, then newest first
        std::sort(matches.begin(), matches.end(), [](const Experience& a, const Experience& b) {
            if (a.company != b.company) return a.company < b.company;
            return a.id > b.id;
        });

        return matches;
    }

    // Parses structured placement manual blocks ("Company: ...", "Role: ...", etc.)
    int parseAndAddManual(const std::string& rawText, const std::string& sourceName) {
        std::stringstream ss(rawText);
        std::string line;

        Experience current;
        std::string activeField;
        bool hasCompany = false;
        int addedCount = 0;

        auto commitCurrent = [&]() {
            if (!hasCompany || trim(current.company).empty()) return;
            current.id = static_cast<int>(records.size()) + 1;
            current.company = trim(current.company);
            current.role = trim(current.role).empty() ? "Software Engineering Intern" : trim(current.role);
            current.roundType = trim(current.roundType).empty() ? "Technical Interview" : trim(current.roundType);
            if (current.minCgpa <= 0.0) current.minCgpa = 7.5;
            current.branch = trim(current.branch).empty() ? "All Branches" : trim(current.branch);
            current.questions = trim(current.questions).empty() ? "Refer to placement manual notes." : trim(current.questions);
            current.prepTips = trim(current.prepTips).empty() ? "Review DSA and core fundamentals." : trim(current.prepTips);
            current.sourceFile = trim(sourceName).empty() ? "Manual_Upload.txt" : trim(sourceName);

            records.push_back(current);
            ++addedCount;

            // Reset builder struct for next entry
            current = Experience{};
            activeField.clear();
            hasCompany = false;
        };

        auto startsWithLabel = [](const std::string& text, const std::string& label, std::string& valueOut) -> bool {
            if (text.size() <= label.size()) return false;
            if (toLower(text.substr(0, label.size())) == toLower(label)) {
                valueOut = trim(text.substr(label.size()));
                return true;
            }
            return false;
        };

        while (std::getline(ss, line)) {
            std::string tLine = trim(line);
            if (tLine == "---" || tLine == "----") {
                commitCurrent();
                continue;
            }

            std::string val;
            if (startsWithLabel(tLine, "Company:", val)) {
                if (hasCompany) commitCurrent();
                current.company = val;
                hasCompany = true;
                activeField = "company";
            } else if (startsWithLabel(tLine, "Role:", val)) {
                current.role = val;
                activeField = "role";
            } else if (startsWithLabel(tLine, "Round:", val)) {
                current.roundType = val;
                activeField = "round";
            } else if (startsWithLabel(tLine, "CGPA:", val)) {
                try { current.minCgpa = std::stod(val); } catch (...) { current.minCgpa = 7.5; }
                activeField = "cgpa";
            } else if (startsWithLabel(tLine, "Branch:", val)) {
                current.branch = val;
                activeField = "branch";
            } else if (startsWithLabel(tLine, "Questions:", val)) {
                current.questions = val;
                activeField = "questions";
            } else if (startsWithLabel(tLine, "Tips:", val)) {
                current.prepTips = val;
                activeField = "tips";
            } else if (!tLine.empty()) {
                // Append continuation lines for multi-line Questions or Tips
                if (activeField == "questions") {
                    current.questions += "\n" + tLine;
                } else if (activeField == "tips") {
                    current.prepTips += " " + tLine;
                }
            }
        }
        commitCurrent();

        if (addedCount > 0) {
            rebuildIndex();
            saveToDisk();
        }
        return addedCount;
    }

    size_t totalCount() const { return records.size(); }
};


// ==============================================================================
// SECTION 3: EMBEDDED FRONTEND UI (HTML + CSS + VANILLA JS)
// ==============================================================================

const char* HTML_UI = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>Placement Experience Search (C++17)</title>
  <style>
    :root {
      --bg: #f8fafc;
      --surface: #ffffff;
      --border: #e2e8f0;
      --text: #0f172a;
      --muted: #475569;
      --primary: #1d4ed8;
      --primary-hover: #1e40af;
      --badge-bg: #eff6ff;
      --badge-text: #1d4ed8;
      --success-bg: #ecfdf5;
      --success-text: #065f46;
      --shadow: 0 1px 3px rgba(15, 23, 42, 0.08);
    }
    @media (prefers-color-scheme: dark) {
      :root {
        --bg: #0b1120;
        --surface: #111827;
        --border: #1f2937;
        --text: #f1f5f9;
        --muted: #94a3b8;
        --primary: #3b82f6;
        --primary-hover: #60a5fa;
        --badge-bg: #1e3a8a;
        --badge-text: #dbeafe;
        --success-bg: #064e3b;
        --success-text: #d1fae5;
        --shadow: 0 2px 6px rgba(0, 0, 0, 0.35);
      }
    }
    * { box-sizing: border-box; }
    body {
      margin: 0;
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
      background: var(--bg);
      color: var(--text);
      line-height: 1.5;
    }
    .container {
      max-width: 1120px;
      margin: 0 auto;
      padding: 24px 16px 48px;
    }
    header {
      display: flex;
      flex-wrap: wrap;
      justify-content: space-between;
      align-items: center;
      gap: 12px;
      margin-bottom: 20px;
    }
    h1 { margin: 0; font-size: 1.55rem; letter-spacing: -0.02em; }
    .subtitle { margin: 4px 0 0; color: var(--muted); font-size: 0.94rem; }
    .btn {
      background: var(--primary);
      color: #fff;
      border: none;
      border-radius: 8px;
      padding: 10px 16px;
      font-weight: 600;
      font-size: 0.9rem;
      cursor: pointer;
    }
    .btn:hover { background: var(--primary-hover); }
    .btn-secondary {
      background: transparent;
      color: var(--text);
      border: 1px solid var(--border);
    }
    .btn-secondary:hover { background: var(--border); }

    .filter-panel {
      background: var(--surface);
      border: 1px solid var(--border);
      border-radius: 12px;
      padding: 16px;
      box-shadow: var(--shadow);
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
      gap: 12px;
      margin-bottom: 18px;
    }
    .field label {
      display: block;
      font-size: 0.76rem;
      font-weight: 700;
      text-transform: uppercase;
      letter-spacing: 0.04em;
      color: var(--muted);
      margin-bottom: 5px;
    }
    .field input, .field select, textarea {
      width: 100%;
      padding: 9px 11px;
      border-radius: 8px;
      border: 1px solid var(--border);
      background: var(--bg);
      color: var(--text);
      font-size: 0.92rem;
    }
    .status-bar {
      display: flex;
      justify-content: space-between;
      align-items: center;
      flex-wrap: wrap;
      gap: 8px;
      margin-bottom: 14px;
      font-size: 0.88rem;
      color: var(--muted);
    }
    .toast {
      padding: 10px 14px;
      border-radius: 8px;
      background: var(--success-bg);
      color: var(--success-text);
      font-size: 0.9rem;
      margin-bottom: 16px;
      display: none;
    }
    .upload-box {
      background: var(--surface);
      border: 1px solid var(--border);
      border-radius: 12px;
      padding: 18px;
      margin-bottom: 20px;
      box-shadow: var(--shadow);
      display: none;
    }
    .upload-box.open { display: block; }
    .upload-grid {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 16px;
      margin-top: 12px;
    }
    @media (max-width: 720px) { .upload-grid { grid-template-columns: 1fr; } }

    .cards {
      display: grid;
      grid-template-columns: repeat(auto-fill, minmax(330px, 1fr));
      gap: 16px;
    }
    .card {
      background: var(--surface);
      border: 1px solid var(--border);
      border-radius: 12px;
      padding: 18px;
      box-shadow: var(--shadow);
      display: flex;
      flex-direction: column;
      gap: 10px;
    }
    .card-top {
      display: flex;
      justify-content: space-between;
      align-items: flex-start;
      gap: 8px;
    }
    .company-name { font-size: 1.15rem; font-weight: 700; margin: 0; }
    .role-title { font-size: 0.88rem; color: var(--muted); margin: 2px 0 0; }
    .badges { display: flex; flex-wrap: wrap; gap: 6px; }
    .badge {
      background: var(--badge-bg);
      color: var(--badge-text);
      font-size: 0.76rem;
      font-weight: 600;
      padding: 3px 9px;
      border-radius: 999px;
    }
    .section-label {
      font-size: 0.75rem;
      font-weight: 700;
      text-transform: uppercase;
      letter-spacing: 0.04em;
      color: var(--muted);
      margin-bottom: 3px;
    }
    .pre-text { white-space: pre-line; font-size: 0.9rem; margin: 0; }
    .tip-box {
      background: var(--bg);
      border-left: 3px solid var(--primary);
      padding: 8px 10px;
      border-radius: 6px;
      font-size: 0.88rem;
    }
    .card-footer {
      margin-top: auto;
      padding-top: 8px;
      border-top: 1px solid var(--border);
      font-size: 0.78rem;
      color: var(--muted);
    }
  </style>
</head>
<body>
  <div class="container">
    <header>
      <div>
        <h1>Placement &amp; Internship Experience Search</h1>
        <p class="subtitle">C++17 Search Engine — Filter interview manuals by company, round, CGPA, and branch</p>
      </div>
      <div style="display:flex; gap:8px;">
        <button class="btn btn-secondary" onclick="toggleUploadBox()">+ Import Manual Entries</button>
        <button class="btn" onclick="resetFilters()">Reset Filters</button>
      </div>
    </header>

    <div id="toast" class="toast"></div>

    <section id="uploadBox" class="upload-box">
      <div style="display:flex; justify-content:space-between; align-items:center;">
        <strong>Parse Placement Manual Text into C++ Storage</strong>
        <button class="btn btn-secondary" style="padding:4px 10px;" onclick="toggleUploadBox()">Close</button>
      </div>
      <div class="upload-grid">
        <div>
          <p style="font-size:0.88rem; color:var(--muted); margin-top:6px;">
            Upload an exported <code>.txt</code> placement manual file to parse and save entries to disk:
          </p>
          <input type="file" id="manualFileInput" accept=".txt" style="margin:8px 0;" />
          <br />
          <button class="btn" onclick="uploadTxtFile()">Import .TXT Manual</button>
        </div>
        <div>
          <p style="font-size:0.88rem; color:var(--muted); margin-top:6px;">
            Or paste text copied from any college Placement Manual PDF:
          </p>
          <textarea id="rawManualText" rows="6">Company: Atlassian
Role: Software Engineering Intern
Round: Technical Interview
CGPA: 8.0
Branch: CSE / IT
Questions: Design a rate limiter; HashMap collision handling.
Tips: Discuss time/space trade-offs clearly and test edge cases.</textarea>
          <button class="btn" style="margin-top:8px;" onclick="submitPastedManual()">Parse &amp; Save Entry</button>
        </div>
      </div>
    </section>

    <section class="filter-panel">
      <div class="field">
        <label for="companyInput">Company</label>
        <input id="companyInput" type="text" placeholder="e.g. Visa, Microsoft..." oninput="fetchExperiences()" />
      </div>
      <div class="field">
        <label for="roundSelect">Round Type</label>
        <select id="roundSelect" onchange="fetchExperiences()">
          <option value="all">All Rounds</option>
          <option value="Online Assessment">Online Assessment</option>
          <option value="Technical Interview">Technical Interview</option>
          <option value="HR / Managerial">HR / Managerial</option>
        </select>
      </div>
      <div class="field">
        <label for="cgpaInput">Your CGPA (Eligibility)</label>
        <input id="cgpaInput" type="number" step="0.01" min="0" max="10" placeholder="e.g. 8.53" oninput="fetchExperiences()" />
      </div>
      <div class="field">
        <label for="branchSelect">Branch</label>
        <select id="branchSelect" onchange="fetchExperiences()">
          <option value="all">All Branches</option>
          <option value="CSE">CSE</option>
          <option value="IT">IT</option>
          <option value="ECE">ECE</option>
        </select>
      </div>
      <div class="field">
        <label for="keywordInput">Topic / Question Keyword</label>
        <input id="keywordInput" type="text" placeholder="e.g. linked list, pointers..." oninput="fetchExperiences()" />
      </div>
    </section>

    <div class="status-bar">
      <span id="resultCount">Loading experiences...</span>
      <span>Backend: <code>C++17 STL &amp; HTTP Server</code> | Storage: <code>placement_data.txt</code></span>
    </div>

    <main id="cardsContainer" class="cards"></main>
  </div>

  <script>
    function showToast(msg) {
      const t = document.getElementById("toast");
      t.textContent = msg;
      t.style.display = "block";
      setTimeout(() => { t.style.display = "none"; }, 4500);
    }

    function toggleUploadBox() {
      document.getElementById("uploadBox").classList.toggle("open");
    }

    function resetFilters() {
      document.getElementById("companyInput").value = "";
      document.getElementById("roundSelect").value = "all";
      document.getElementById("cgpaInput").value = "";
      document.getElementById("branchSelect").value = "all";
      document.getElementById("keywordInput").value = "";
      fetchExperiences();
    }

    function escapeHtml(str) {
      return String(str)
        .replace(/&/g, "&amp;")
        .replace(/</g, "&lt;")
        .replace(/>/g, "&gt;")
        .replace(/"/g, "&quot;");
    }

    async function fetchExperiences() {
      const params = new URLSearchParams({
        company: document.getElementById("companyInput").value,
        round: document.getElementById("roundSelect").value,
        max_cgpa: document.getElementById("cgpaInput").value,
        branch: document.getElementById("branchSelect").value,
        q: document.getElementById("keywordInput").value
      });

      const res = await fetch(`/api/experiences?${params.toString()}`);
      const data = await res.json();

      document.getElementById("resultCount").textContent =
        `Showing ${data.count} matching experience record(s)`;

      const container = document.getElementById("cardsContainer");
      if (!data.results.length) {
        container.innerHTML = `<p style="color:var(--muted);">No matching experiences found. Try adjusting filters or importing new entries.</p>`;
        return;
      }

      container.innerHTML = data.results.map(item => `
        <article class="card">
          <div class="card-top">
            <div>
              <h2 class="company-name">${escapeHtml(item.company)}</h2>
              <p class="role-title">${escapeHtml(item.role)}</p>
            </div>
            <span class="badge">Min CGPA: ${Number(item.min_cgpa).toFixed(2)}</span>
          </div>
          <div class="badges">
            <span class="badge">${escapeHtml(item.round_type)}</span>
            <span class="badge">${escapeHtml(item.branch)}</span>
          </div>
          <div>
            <div class="section-label">Common Questions</div>
            <p class="pre-text">${escapeHtml(item.questions)}</p>
          </div>
          <div class="tip-box">
            <div class="section-label">Prep Tips</div>
            <div>${escapeHtml(item.prep_tips)}</div>
          </div>
          <div class="card-footer">Source: ${escapeHtml(item.source_file)}</div>
        </article>
      `).join("");
    }

    async function sendManualPayload(filename, rawText) {
      const formBody = new URLSearchParams({ filename, text: rawText });
      const res = await fetch("/api/upload", {
        method: "POST",
        headers: { "Content-Type": "application/x-www-form-urlencoded" },
        body: formBody.toString()
      });
      const data = await res.json();
      showToast(data.message);
      fetchExperiences();
    }

    function uploadTxtFile() {
      const input = document.getElementById("manualFileInput");
      if (!input.files || !input.files.length) {
        showToast("Please select a .txt manual file first.");
        return;
      }
      const file = input.files[0];
      const reader = new FileReader();
      reader.onload = () => sendManualPayload(file.name, reader.result);
      reader.readAsText(file);
    }

    function submitPastedManual() {
      const rawText = document.getElementById("rawManualText").value;
      sendManualPayload("Placement_Manual_Paste.txt", rawText);
    }

    fetchExperiences();
  </script>
</body>
</html>
)HTML";


// ==============================================================================
// SECTION 4: JSON SERIALIZER & HTTP REST SERVER
// ==============================================================================

std::string serializeExperiencesToJson(const std::vector<Experience>& list) {
    std::ostringstream json;
    json << "{\"count\":" << list.size() << ",\"results\":[";
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& e = list[i];
        if (i > 0) json << ",";
        json << "{"
             << "\"id\":" << e.id << ","
             << "\"company\":\"" << escapeJson(e.company) << "\","
             << "\"role\":\"" << escapeJson(e.role) << "\","
             << "\"round_type\":\"" << escapeJson(e.roundType) << "\","
             << "\"min_cgpa\":" << e.minCgpa << ","
             << "\"branch\":\"" << escapeJson(e.branch) << "\","
             << "\"questions\":\"" << escapeJson(e.questions) << "\","
             << "\"prep_tips\":\"" << escapeJson(e.prepTips) << "\","
             << "\"source_file\":\"" << escapeJson(e.sourceFile) << "\""
             << "}";
    }
    json << "]}";
    return json.str();
}

void sendHttpResponse(SocketType clientSock, int statusCode, const std::string& contentType, const std::string& body) {
    std::string statusText = (statusCode == 200) ? "OK" : "Not Found";
    std::ostringstream response;
    response << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n"
             << "Content-Type: " << contentType << "\r\n"
             << "Content-Length: " << body.size() << "\r\n"
             << "Connection: close\r\n\r\n"
             << body;
    std::string raw = response.str();
    send(clientSock, raw.c_str(), static_cast<int>(raw.size()), 0);
}

void handleClientConnection(SocketType clientSock, PlacementDatabase& db) {
    std::string request;
    char buffer[4096];
    size_t headerEnd = std::string::npos;

    // Read HTTP headers
    while ((headerEnd = request.find("\r\n\r\n")) == std::string::npos) {
        int bytesRead = recv(clientSock, buffer, sizeof(buffer), 0);
        if (bytesRead <= 0) break;
        request.append(buffer, bytesRead);
        if (request.size() > 1024 * 1024) break; // 1 MB safety cap
    }
    if (headerEnd == std::string::npos) {
        closeSocket(clientSock);
        return;
    }

    std::string headersPart = request.substr(0, headerEnd);
    std::string bodyPart = request.substr(headerEnd + 4);

    // Check Content-Length for POST requests and read remaining body bytes
    size_t contentLength = 0;
    std::string lowerHeaders = toLower(headersPart);
    size_t clPos = lowerHeaders.find("content-length:");
    if (clPos != std::string::npos) {
        size_t lineEnd = lowerHeaders.find("\r\n", clPos);
        std::string clVal = trim(lowerHeaders.substr(clPos + 15, lineEnd - (clPos + 15)));
        try { contentLength = static_cast<size_t>(std::stoul(clVal)); } catch (...) {}
    }
    while (bodyPart.size() < contentLength) {
        int bytesRead = recv(clientSock, buffer, sizeof(buffer), 0);
        if (bytesRead <= 0) break;
        bodyPart.append(buffer, bytesRead);
    }

    // Parse request line: "GET /api/experiences?company=Visa HTTP/1.1"
    std::istringstream reqLineStream(headersPart);
    std::string method, target;
    reqLineStream >> method >> target;

    std::string path = target;
    std::string queryString;
    size_t qPos = target.find('?');
    if (qPos != std::string::npos) {
        path = target.substr(0, qPos);
        queryString = target.substr(qPos + 1);
    }

    if (method == "GET" && path == "/") {
        sendHttpResponse(clientSock, 200, "text/html; charset=utf-8", HTML_UI);
    } else if (method == "GET" && path == "/api/experiences") {
        auto params = parseUrlEncoded(queryString);
        auto results = db.search(
            params["company"],
            params["round"],
            params["max_cgpa"],
            params["branch"],
            params["q"]
        );
        sendHttpResponse(clientSock, 200, "application/json; charset=utf-8", serializeExperiencesToJson(results));
    } else if (method == "POST" && path == "/api/upload") {
        auto form = parseUrlEncoded(bodyPart);
        int count = db.parseAndAddManual(form["text"], form["filename"]);
        std::ostringstream json;
        if (count > 0) {
            json << "{\"inserted\":" << count
                 << ",\"message\":\"Parsed and saved " << count << " experience record(s) in C++ storage!\"}";
        } else {
            json << "{\"inserted\":0,\"message\":\"No 'Company: ...' entries found. Check format.\"}";
        }
        sendHttpResponse(clientSock, 200, "application/json; charset=utf-8", json.str());
    } else {
        sendHttpResponse(clientSock, 404, "application/json; charset=utf-8", "{\"error\":\"Not found\"}");
    }

    closeSocket(clientSock);
}

void runHttpServer(PlacementDatabase& db, int port) {
#ifdef _WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif

    SocketType serverSock = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSock == INVALID_SOCK) {
        std::cerr << "Error: Failed to create socket.\n";
        return;
    }

    int opt = 1;
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // 127.0.0.1
    addr.sin_port = htons(static_cast<uint16_t>(port));

    if (bind(serverSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        std::cerr << "Error: Could not bind to port " << port << ".\n";
        closeSocket(serverSock);
        return;
    }

    listen(serverSock, 16);
    std::cout << "========================================================\n";
    std::cout << " Placement Experience Search (C++17) is running!\n";
    std::cout << " Open in browser: http://localhost:" << port << "\n";
    std::cout << " Loaded records : " << db.totalCount() << " (saved in placement_data.txt)\n";
    std::cout << " Press Ctrl+C to stop.\n";
    std::cout << "========================================================\n";

    while (true) {
        SocketType clientSock = accept(serverSock, nullptr, nullptr);
        if (clientSock != INVALID_SOCK) {
            handleClientConnection(clientSock, db);
        }
    }

    closeSocket(serverSock);
#ifdef _WIN32
    WSACleanup();
#endif
}


// ==============================================================================
// SECTION 5: OPTIONAL TERMINAL CLI MODE (`./placement_search --cli`)
// ==============================================================================

void runCliMode(PlacementDatabase& db) {
    while (true) {
        std::cout << "\n--- Placement Experience Search (C++ CLI) ---\n"
                  << "1. Search & Filter Experiences\n"
                  << "2. Add New Manual Entry\n"
                  << "3. Exit\n"
                  << "Choice: ";
        std::string choice;
        std::getline(std::cin, choice);

        if (choice == "1") {
            std::string comp, round, cgpa, branch, kw;
            std::cout << "Company (blank for all): "; std::getline(std::cin, comp);
            std::cout << "Round (Online Assessment / Technical Interview / blank): "; std::getline(std::cin, round);
            std::cout << "Your CGPA (e.g. 8.53, or blank): "; std::getline(std::cin, cgpa);
            std::cout << "Branch (CSE / IT / ECE / blank): "; std::getline(std::cin, branch);
            std::cout << "Keyword (e.g. linked list, pointers, or blank): "; std::getline(std::cin, kw);

            auto results = db.search(comp, round, cgpa, branch, kw);
            std::cout << "\nFound " << results.size() << " matching record(s):\n";
            for (const auto& r : results) {
                std::cout << "----------------------------------------\n"
                          << r.company << " | " << r.role << " (" << r.roundType << ")\n"
                          << "Min CGPA: " << r.minCgpa << " | Branch: " << r.branch << "\n"
                          << "Questions:\n" << r.questions << "\n"
                          << "Prep Tips: " << r.prepTips << "\n";
            }
        } else if (choice == "2") {
            std::string comp, role, round, cgpa, branch, q, tips;
            std::cout << "Company: "; std::getline(std::cin, comp);
            std::cout << "Role: "; std::getline(std::cin, role);
            std::cout << "Round: "; std::getline(std::cin, round);
            std::cout << "Min CGPA: "; std::getline(std::cin, cgpa);
            std::cout << "Branch: "; std::getline(std::cin, branch);
            std::cout << "Questions: "; std::getline(std::cin, q);
            std::cout << "Prep Tips: "; std::getline(std::cin, tips);

            std::string block = "Company: " + comp + "\nRole: " + role + "\nRound: " + round +
                                "\nCGPA: " + cgpa + "\nBranch: " + branch +
                                "\nQuestions: " + q + "\nTips: " + tips + "\n";
            int added = db.parseAndAddManual(block, "CLI_Entry.txt");
            std::cout << "Saved " << added << " entry to placement_data.txt!\n";
        } else if (choice == "3") {
            break;
        }
    }
}


// ==============================================================================
// SECTION 6: MAIN ENTRY POINT
// ==============================================================================

int main(int argc, char* argv[]) {
    PlacementDatabase db("placement_data.txt");

    if (argc > 1 && std::string(argv[1]) == "--cli") {
        runCliMode(db);
    } else {
        runHttpServer(db, 8080);
    }
    return 0;
}