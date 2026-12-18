// Minimal SCPI parser: header matching (long/short forms, optional [nodes]), queries, numeric parameters with
// units, character data, strings, definite-length blocks, an IEEE 488.2 style error queue.
// Each ';'-separated unit is matched from the root (no SCPI path inheritance). Host-tested (test_scpi).
#pragma once
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace scpi {

struct Param {
	enum Kind { NUM, WORD, STR, BLOCK } kind;
	double num;          // NUM: value after unit scaling
	std::string text;    // WORD: upper-cased; STR: without quotes; BLOCK: raw bytes; NUM: original text
	bool has_unit;
};

struct Ctx {
	std::vector<Param> params;
	bool query = false;
	std::string out;     // a query's answer
	int err = 0;         // a handler sets an SCPI error code here
	bool remote = false; // the line came over the network (TCP, the web page), not USB
};

using Handler = std::function<void(Ctx &)>;

class Parser {
public:
	static constexpr size_t QUEUE_MAX = 10;
	void add(const char *pattern, Handler h);
	// response without '\n', "" when the line has no query; remote: from the network rather than USB
	std::string execute(const std::string &line, bool remote = false);
	void push_error(int code);
	std::string pop_error();
	size_t error_count() const { return errors_.size(); }
	unsigned errors_pushed() const { return pushed_; }   // monotonic: lets a caller see whether its line failed
	int last_error() const { return last_; }               // the most recently pushed code
	void clear_errors() { errors_.clear(); }

private:
	struct Node { std::string longf, shortf; bool optional; };
	struct Entry { std::vector<Node> nodes; Handler h; };
	bool match(const Entry &e, const std::vector<std::string> &mn) const;
	std::vector<Entry> entries_;
	std::deque<int> errors_;
	unsigned pushed_ = 0;
	int last_ = 0;
};

double unit_scale(const std::string &suffix, bool *ok);
const char *error_text(int code);

}  // namespace scpi
