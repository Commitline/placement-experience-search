Placement & Internship Experience Search (C++17) : 

A lightweight, searchable placement and internship manual application built in C++17. It turns unstructured placement manual notes into a structured, filterable database with both a local web interface and a terminal CLI mode.


Features : 

Multi-Criteria Search & Filtering: Filter past interview experiences by Company, Round Type (Online Assessment, Technical Interview, HR / Managerial), CGPA Eligibility (shows roles where minCgpa <= yourCgpa), Branch (CSE, IT, ECE), and Topic Keywords (e.g., linked list, pointers, hashing).

Manual Parser & Disk Persistence: Parses structured placement manual entries (Company:, Role:, Round:, CGPA:, Branch:, Questions:, Tips:) and persists records across runs in placement_data.txt.

Dual Mode (Web UI + CLI): Includes a built-in cross-platform HTTP server serving an interactive search UI at http://localhost:8080 as well as a pure terminal menu mode (--cli).


C++ Architecture & Data StructuresObject : 

Oriented Design (struct Experience & class PlacementDatabase): Encapsulates storage (private) and exposes clean search() and parseAndAddManual() methods (public) so in-memory indexes and disk storage stay synchronized.


STL Containers & Algorithms:

std::vector<Experience> for sequential traversal and multi-field filtering.std::unordered_map<std::string, std::vector<size_t>> as a hash-map index for $O(1)$ average-time company lookups.

std::sort with a custom comparator to order matching results alphabetically by company.

File I/O & String Parsing: Uses std::ifstream, std::ofstream, and std::stringstream for line-by-line parsing and delimited file serialization.



How to Compile & Run : 

macOS / Linux : g++ -std=c++17 -O2 placement_search.cpp -o placement_search./placement_search

Windows (MinGW / g++) : g++ -std=c++17 -O2 placement_search.cpp -o placement_search.exe -lws2_32 placement_search.exe

Open http://localhost:8080 in your browser to search or import manual entries.

To run in terminal-only mode instead:  ./placement_search --cli



Sample Manual Entry Format:

Company: Visa

Role: Sophomore Software Engineering Intern

Round: Technical Interview
CGPA: 8.0

Branch: CSE / IT / ECE

Questions: Reverse a singly linked list; Explain OOP pillars with examples.

Tips: Think out loud step-by-step and verify edge cases.

