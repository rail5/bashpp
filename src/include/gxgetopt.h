/**
 * Copyright (C) 2026 Andrew S. Rightenburg
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GXGetOpt (Generalized, eXtended GetOpt) is a C++20, header-only, platform-agnostic, compile-time-configured CLI option parser.
 *
 * It is viewed as a compile-time parser generator taking configuration and option definitions to produce an efficient runtime parser,
 * parsing a superset of the grammars recognized by getopt_long, with additional features such as:
 * - Customizable option prefixes (default "-" and "--")
 * - Support for negated option prefixes (such as "+" or "no-")
 * - Compile-time help string generation and formatting
 * - Compile-time grammar validation (guaranteeing no possible parsing ambiguity)
 *
 * The default configuration parses a grammar directly compatible with getopt_long, a familiar syntax for CLI users.
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#ifndef GXGETOPT_H_
#define GXGETOPT_H_

#if __cplusplus < 202002L
#error "gxgetopt.h requires C++20 or later"
#endif

#include <algorithm>
#include <string_view>
#include <string>
#include <cstdint>
#include <array>
#include <stdexcept>
#include <optional>
#include <type_traits>
#include <utility>
#include <span>
#include <cstddef>
#include <variant>
#include <vector>

namespace GXGetOpt {

namespace Helpers {

#if __cplusplus >= 202302L
template <class T>
constexpr bool vector_contains(const std::vector<T>& vec, const T& value) {
	return std::ranges::contains(vec, value);
}

constexpr bool string_contains(const std::string& str, char c) {
	return str.contains(c);
}
#else
template <class T>
constexpr bool vector_contains(const std::vector<T>& vec, const T& value) {
	for (const auto& elem : vec) {
		if (elem == value) return true;
	}
	return false;
}

constexpr bool string_contains(const std::string& str, char c) {
	return str.find(c) != std::string::npos;
}
#endif

constexpr bool is_whitespace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
constexpr bool is_whitespace_but_not_newline(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v'; }

template<std::size_t N>
struct FixedString {
	std::array<char, N> data{};
	std::size_t size = 0;
	constexpr FixedString() noexcept = default;
	constexpr FixedString(const char (&str)[N]) noexcept {
		while (size + 1 < N && str[size] != '\0') {
			data[size] = str[size];
			size++;
		}
		if (size < N) data[size] = '\0';
	}
	constexpr ~FixedString() noexcept = default;
	constexpr FixedString(const FixedString& other) noexcept = default;
	constexpr FixedString(FixedString&& other) noexcept = default;
	constexpr FixedString& operator=(const FixedString& other) noexcept = default;
	constexpr FixedString& operator=(FixedString&& other) noexcept = default;

	constexpr const char* c_str() const { return data.data(); }

	constexpr char& operator[](std::size_t index) { return data[index]; }
	constexpr const char& operator[](std::size_t index) const { return data[index]; }
	constexpr const char& at(std::size_t index) const { return data.at(index); }

	constexpr void append(const char* str) {
		std::size_t index = 0;
		while (str[index] != '\0' && size < N) {
			data[size++] = str[index++];
		}
	}

	constexpr void append(char c) {
		if (size < N) data[size++] = c;
	}

	constexpr void append(char c, std::size_t count) {
		for (std::size_t i = 0; i < count && size < N; i++) {
			data[size++] = c;
		}
	}

	constexpr void append(std::string_view sv) {
		for (std::size_t i = 0; i < sv.size() && size < N; i++) {
			data[size++] = sv[i];
		}
	}

	constexpr std::string_view view() const { return std::string_view(data.data(), size); }
	constexpr operator std::string_view() const { return view(); }

	constexpr std::size_t length() const { return size; }

	constexpr bool empty() const { return size == 0; }

	constexpr std::optional<std::size_t> find(char c, std::size_t start = 0) const {
		for (std::size_t i = start; i < size; i++) {
			if (data[i] == c) return i;
		}
		return std::nullopt;
	}

	constexpr std::optional<std::size_t> find_first_of(const char* chars, std::size_t start = 0) const {
		for (std::size_t i = start; i < size; i++) {
			for (std::size_t j = 0; chars[j] != '\0'; j++) {
				if (data[i] == chars[j]) return i;
			}
		}
		return std::nullopt;
	}

	constexpr bool contains(char c) const {
		for (std::size_t i = 0; i < size; i++) {
			if (data[i] == c) return true;
		}
		return false;
	}

	constexpr bool contains(const char* chars) const {
		return find_first_of(chars) != std::nullopt;
	}

	/**
	 * @brief Get the next word from the string, starting from the given index.
	 *
	 * A word is defined as a sequence of non-whitespace characters.
	 *
	 * The returned pair contains the word as a string_view and the index of the next character after the word.
	 *
	 * @param start The index to start searching for the next word.
	 * @return constexpr std::pair<std::string_view, std::size_t> A pair containing the next word and the index of the next character after the word.
	 */
	constexpr std::pair<std::string_view, std::size_t> get_next_word(std::size_t start) const {
		// Skip leading whitespace
		while (start < size && is_whitespace(data[start])) start++;
		if (start >= size) return {std::string_view(), start}; // No more words
		std::size_t word_start = start;
		while (start < size && !is_whitespace(data[start])) start++;
		return {std::string_view(data.data() + word_start, start - word_start), start};
	}

};

// Deduction guide for FixedString to allow for easier construction from string literals
template <std::size_t N>
FixedString(const char (&)[N]) -> FixedString<N>;

} // namespace Helpers

/**
 * @brief Represents the requirement of an argument for an option.
 */
enum class ArgumentRequirement : std::uint8_t {
	NoArgument = 0,
	RequiredArgument = 1,
	OptionalArgument = 2,
};

static constexpr ArgumentRequirement NoArgument = ArgumentRequirement::NoArgument;
static constexpr ArgumentRequirement RequiredArgument = ArgumentRequirement::RequiredArgument;
static constexpr ArgumentRequirement OptionalArgument = ArgumentRequirement::OptionalArgument;

using ShortOpt = std::int32_t;

/**
 * @brief A compile-time option definition
 *
 * @tparam short_opt The short option character, or otherwise a unique *non-negative* integer value to identify the option. Negative values are reserved for sentinels.
 * @tparam long_opt The long option string, or an empty string if no long option is desired. Must not contain '=' character.
 * @tparam description The description of the option, used for help text.
 * @tparam arg_requirement The requirement of an argument for the option. Can be NoArgument, RequiredArgument, or OptionalArgument.
 * @tparam placeholder_text The placeholder text for the argument, used for help text. Defaults to "arg".
 */
template <
	ShortOpt short_opt,
	Helpers::FixedString long_opt,
	Helpers::FixedString description,
	ArgumentRequirement arg_requirement = ArgumentRequirement::NoArgument,
	Helpers::FixedString placeholder_text = "arg"
>
struct Option {
	static constexpr auto shortOption = short_opt;
	static constexpr auto longOption = long_opt;
	static constexpr auto descriptionText = description;
	static constexpr auto argumentPlaceholder = placeholder_text;
	static constexpr ArgumentRequirement argRequirement = arg_requirement;

	static constexpr bool canBeParsedByShortOption() { return shortOption >= 33 && shortOption <= 126; } // Printable (non-whitespace) ASCII range
	static constexpr bool canBeParsedByLongOption() { return !longOption.empty(); }

	static_assert(canBeParsedByShortOption() || canBeParsedByLongOption(), "Option must have at least one parseable short or long option.");
	static_assert(!longOption.contains('='), "Long option cannot contain '=' character.");
	static_assert(shortOption >= 0, "Short option must be non-negative. Negative values are reserved for sentinels.");
};

/**
 * @brief Special sentinel values for ParsedOption::shortOption to indicate special cases.
 */
enum Sentinel : std::int8_t {
	NonOptionArgument = -1,
	EndOfInput = -2,
	MissingRequiredArgument = -3,
	UnrecognizedOption = -4,
};

template <class T>
concept option_like = requires {
	std::remove_cvref_t<T>::shortOption;
	std::remove_cvref_t<T>::longOption;
	std::remove_cvref_t<T>::descriptionText;
	std::remove_cvref_t<T>::argumentPlaceholder;
	std::remove_cvref_t<T>::argRequirement;
};

struct OptionView {
	ShortOpt shortOption = '\0';
	std::string_view longOption;
	std::string_view description;
	ArgumentRequirement argRequirement = ArgumentRequirement::NoArgument;
	std::string_view argumentPlaceholder;

	constexpr bool canBeParsedByShortOption() const { return shortOption >= 33 && shortOption <= 126; } // Printable (non-whitespace) ASCII range
	constexpr bool canBeParsedByLongOption() const { return !longOption.empty(); }

	constexpr OptionView() noexcept = default;
	constexpr OptionView(option_like auto&& option) noexcept
		: shortOption(option.shortOption),
		longOption(option.longOption),
		description(option.descriptionText),
		argRequirement(option.argRequirement),
		argumentPlaceholder(option.argumentPlaceholder) {}
	constexpr OptionView(ShortOpt short_opt, std::string_view long_opt, std::string_view desc, ArgumentRequirement arg_req, std::string_view placeholder) noexcept
		: shortOption(short_opt),
		longOption(long_opt),
		description(desc),
		argRequirement(arg_req),
		argumentPlaceholder(placeholder) {}

	constexpr std::string generateHelpStringLabel(std::string_view shortopt_prefix, std::string_view longopt_prefix) const {
		/*
		Format (assuming shortopt_prefix = '-', longopt_prefix = '--'):
		-x, --example <arg>
		-x, --example
		-x, --example[=arg]
		-x <arg>
		-x
		-x[arg]
		--example <arg>
		--example
		--example[=arg]
		Obviously substitute the actual user-defined prefixes.
		*/
		std::string label;
		if (canBeParsedByShortOption()) {
			label += shortopt_prefix;
			label += static_cast<char>(shortOption);
			if (canBeParsedByLongOption()) label += ", ";
		}
		if (canBeParsedByLongOption()) {
			label += longopt_prefix;
			label += longOption;
		}
		if (argRequirement == ArgumentRequirement::RequiredArgument) {
			label += " <";
			label += argumentPlaceholder;
			label += '>';
		} else if (argRequirement == ArgumentRequirement::OptionalArgument) {
			label += '[';
			if (canBeParsedByLongOption()) label += '=';
			label += argumentPlaceholder;
			label += ']';
		}
		return label;
	}

	constexpr std::vector<std::string> formatDescriptionLines(std::size_t startColumn, std::size_t maxWidth = 78) const {
		// Return a vector s.t. each element is one line of the option description,
		// and s.t. each line is not longer than maxWidth - startColumn characters,
		// and s.t. no line is broken in the middle of a word, unless a single word is itself longer than a whole line can be,
		// in which case:
		// 1. the word is broken at maxWidth - startColumn - 1 characters
		// 2. a hyphen is added, unless the last character before the break was already a hyphen,
		// 3. the rest of the word continues on the next line, possibly broken again if it is still too long for a line.
		std::vector<std::string> lines;
		std::string currentLine;
		std::size_t currentColumn = startColumn;
		std::size_t lineLength = maxWidth - startColumn;
		std::size_t index = 0;

		auto get_next_word_or_newline = [&](std::string_view str, std::size_t start) -> std::pair<std::string_view, std::size_t> {
			// Either return the new word, or if we find a newline among the preceding whitespace, return a newline instead of the word.
			std::size_t i = start;
			while (i < str.length() && Helpers::is_whitespace_but_not_newline(str[i])) i++;
			if (i >= str.length()) return {std::string_view(), i}; // No more words
			if (str[i] == '\n') return {std::string_view(&str[i], 1), i + 1};
			std::size_t word_start = i;
			while (i < str.length() && !Helpers::is_whitespace(str[i])) i++;
			return {std::string_view(str.data() + word_start, i - word_start), i};
		};

		while (index < description.length()) {
			auto [word, nextIndex] = get_next_word_or_newline(description, index);
			if (word.empty()) break; // No more words
			if (word == "\n") {
				lines.push_back(currentLine);
				currentLine.clear();
				currentColumn = startColumn;
				index = nextIndex;
				continue;
			}
			std::size_t remainingSpace = maxWidth - currentColumn;
			if (remainingSpace == 0) {
				lines.push_back(currentLine);
				currentLine.clear();
				currentColumn = startColumn;
				remainingSpace = maxWidth - currentColumn;
			}
			if (word.length() > lineLength) {
				std::size_t cutPosition = remainingSpace - 1;
				if (word[cutPosition - 1] == '-') cutPosition--; // If it's not already a hyphen, we need to cut one further back so we can add a hyphen at the end of the line.
				currentLine += std::string(word.begin(), word.begin() + cutPosition);
				if (currentLine.back() != '-') currentLine += '-';
				lines.push_back(currentLine);
				currentLine.clear();
				currentColumn = startColumn;
				while (cutPosition < word.length()) {
					std::size_t nextCut = std::min(cutPosition + lineLength - 1, word.length());
					if (nextCut < word.length() && word[nextCut - 1] == '-') nextCut--; // same as above
					currentLine += std::string(word.begin() + cutPosition, word.begin() + nextCut);
					if (nextCut < word.length() && currentLine.back() != '-') currentLine += '-';
					if (nextCut < word.length()) {
						lines.push_back(currentLine);
						currentLine.clear();
					}
					cutPosition = nextCut;
				}
				currentColumn = startColumn;
			} else if (word.length() + 1 > remainingSpace) {
				lines.push_back(currentLine);
				currentLine.clear();
				currentLine += std::string(word);
				currentColumn = startColumn + word.length();
			} else {
				if (!currentLine.empty()) {
					currentLine += ' ';
					currentColumn++;
				}
				currentLine += std::string(word);
				currentColumn += word.length();
			}
			index = nextIndex;
		}
		if (!currentLine.empty()) lines.push_back(currentLine);
		return lines;
	}
};

enum class PrefixType : std::uint8_t {
	NONE = 0b000,
	SHORT = 0b001,
	LONG = 0b010,
	NEGATED_SHORT = 0b101,
	NEGATED_LONG = 0b110,
};
constexpr bool is_short_prefix(PrefixType t) { return static_cast<std::uint8_t>(t) & 0b001; }
constexpr bool is_long_prefix(PrefixType t) { return static_cast<std::uint8_t>(t) & 0b010; }
constexpr bool is_negated_prefix(PrefixType t) { return static_cast<std::uint8_t>(t) & 0b100; }

/**
 * @brief An option parsed from the command line, with its associated argument (if any) and other metadata.
 */
class ParsedOption {
	public:
		ParsedOption() = delete;
		ParsedOption(ShortOpt shortOpt, std::string_view receivedOpt, PrefixType prefix, std::optional<std::string_view> arg = std::nullopt) noexcept
			: shortOption(shortOpt), receivedOption(receivedOpt), argument(arg), prefixType(prefix) {}

		/**
		 * @brief Get the short option character or unique integer value that identifies this option.
		 *
		 * This may be any one of the Sentinel values if the option is a special case (e.g., a non-option argument, end of input, missing required argument, or unrecognized option).
		 *
		 * @return ShortOpt The short option character (if it was a short option) or the unique integer value (if a long-only option).
		 */
		ShortOpt getShortOption() const { return shortOption; }

		/**
		 * @brief Get the actual string that was parsed for this option, which may have been the short option or the long option.
		 *
		 * This string will contain only the option itself, without any argument or prefix,
		 * and without any other clustered short options that may have been present in the same argument.
		 * E.g., if the input was "-abc" and the parser is currently returning the option for 'b', this will return "b" and "b" alone.
		 *
		 * @return std::string_view The actual option string that was parsed for this option.
		 */
		std::string_view getParsedOptionString() const { return receivedOption; }

		/**
		 * @brief Get the argument received for this option, if any.
		 *
		 * @return const std::optional<std::string_view>& The argument received for this option, or std::nullopt if no argument was provided.
		 * @note If the option does not accept an argument, this will always be std::nullopt.
		 * @note If option requires an argument, this will never be std::nullopt. Missing required arguments are indicated by the shortOption being Sentinel::MissingRequiredArgument, not the actual option's shortOption.
		 */
		const std::optional<std::string_view>& getArgument() const { return argument; }
		bool hasArgument() const { return argument.has_value(); }

		/**
		 * @brief Check if this option was negated (i.e., specified with a "negated" prefix).
		 * This check is only meaningful if the parser is configured to support negated options.
		 *
		 * @return true if the option was negated, false otherwise.
		 * @note If the parser is not configured to support negated options, this will always return false.
		 */
		bool isNegated() const { return is_negated_prefix(prefixType); }

		/**
		 * @brief Check if this option was parsed as a short option (i.e., with a short option prefix)
		 *
		 * @return true if the option was parsed as a short option, false otherwise.
		 */
		bool isShortOption() const { return is_short_prefix(prefixType); }

		/**
		 * @brief Check if this option was parsed as a long option (i.e., with a long option prefix)
		 *
		 * @return true if the option was parsed as a long option, false otherwise.
		 */
		bool isLongOption() const { return is_long_prefix(prefixType); }

		bool isNonOptionArgument() const { return shortOption == Sentinel::NonOptionArgument; }
		bool isEndOfInput() const { return shortOption == Sentinel::EndOfInput; }
		bool isMissingRequiredArgument() const { return shortOption == Sentinel::MissingRequiredArgument; }
		bool isUnrecognizedOption() const { return shortOption == Sentinel::UnrecognizedOption; }

		operator bool() const { return !isEndOfInput(); }
	private:
		/// @brief The unique ShortOpt that identifies this option.
		ShortOpt shortOption;
		/// @brief The actual option string that was parsed, which may have been the short option or the long option.
		std::string_view receivedOption;
		/// @brief The argument received for this option, if any.
		std::optional<std::string_view> argument;
		/// @brief The prefix type that was used to parse this option, indicating whether it was a shortopt/longopt, and whether it was negated.
		PrefixType prefixType = PrefixType::NONE;
};

/**
 * @brief Configuration for the OptionParser, specifying the prefixes for short and long options, as well as whether negated options are enabled and their prefixes.
 *
 * @tparam ShortPrefix The prefix for short options (default is "-").
 * @tparam LongPrefix The prefix for long options (default is "--").
 * @tparam negatedOptionsEnabled Whether negated options are enabled (default is false).
 * @tparam negated_ShortPrefix The prefix for negated short options (default is "+").
 * @tparam negated_LongPrefix The prefix for negated long options (default is "++").
 */
template <
	Helpers::FixedString ShortPrefix = "-",
	Helpers::FixedString LongPrefix = "--",
	bool negatedOptionsEnabled = false,
	Helpers::FixedString negated_ShortPrefix = "+",
	Helpers::FixedString negated_LongPrefix = "++"
>
struct ParserCFG {
	static constexpr auto short_option_prefix = ShortPrefix;
	static constexpr auto long_option_prefix = LongPrefix;
	static constexpr bool negated_options_enabled = negatedOptionsEnabled;
	static constexpr auto negated_short_option_prefix = negated_ShortPrefix;
	static constexpr auto negated_long_option_prefix = negated_LongPrefix;

	static_assert([]() consteval {
		if (short_option_prefix.view() == long_option_prefix.view()) return false;
		if (negated_options_enabled) {
			if (short_option_prefix.view() == negated_short_option_prefix.view()) return false;
			if (short_option_prefix.view() == negated_long_option_prefix.view()) return false;
			if (long_option_prefix.view() == negated_short_option_prefix.view()) return false;
			if (long_option_prefix.view() == negated_long_option_prefix.view()) return false;
			if (negated_short_option_prefix.view() == negated_long_option_prefix.view()) return false;
		}
		return true;
	}(), "All option prefixes must be unique.");
};

template <class T>
concept parser_cfg_like = requires {
	std::remove_cvref_t<T>::short_option_prefix;
	std::remove_cvref_t<T>::long_option_prefix;
	std::remove_cvref_t<T>::negated_options_enabled;
	std::remove_cvref_t<T>::negated_short_option_prefix;
	std::remove_cvref_t<T>::negated_long_option_prefix;
};

/**
 * @brief A command-line option parser with compile-time configuration and option definitions.
 *
 * @tparam config The configuration for the parser, specifying option prefixes and negation behavior.
 * @tparam Options The compile-time option definitions that the parser recognizes.
 */
template <parser_cfg_like config, option_like... Options>
class OptionParser {
	public:
		/**
		 * @brief Set the input source for the parser, typically from the command-line arguments.
		 *
		 * @param argc The number of command-line arguments.
		 * @param argv The array of command-line argument strings.
		 * @param skip_argv0 Whether to skip the first argument (typically the program name) when parsing options. Defaults to true.
		 * @note This function resets the parser state and prepares it to parse the provided arguments.
		 */
		void setInputSource(int argc, const char* const* argv, bool skip_argv0 = true) {
			input_source = std::pair<int, const char* const*>(argc, argv);
			clearState();
			calculateMaxIndex();
			if (skip_argv0) nextArg();
		}

		/**
		 * @brief Set the input source for the parser using a span of argument strings.
		 *
		 * @param args A span of argument strings to be parsed.
		 * @note This function resets the parser state and prepares it to parse the provided arguments.
		 */
		void setInputSource(std::span<const char* const> args) {
			input_source = args;
			clearState();
			calculateMaxIndex();
		}

		/**
		 * @brief Set the input source for the parser using a span of string views.
		 *
		 * @param args A span of string views representing the arguments to be parsed.
		 * @note This function resets the parser state and prepares it to parse the provided arguments.
		 */
		void setInputSource(std::span<const std::string_view> args) {
			input_source = args;
			clearState();
			calculateMaxIndex();
		}

		/**
		 * @brief Get the help string generated from the option definitions and parser configuration.
		 * The help string is generated and pre-formatted at compile-time, so this function simply returns a view of the pre-generated string.
		 *  - Lines wrap at column 80
		 *  - Option descriptions are aligned
		 *  - Short and long options are displayed with their *non-negated* prefixes
		 *  - Argument requirements are indicated with angle brackets for required arguments and square brackets for optional arguments
		 * The help string is suitable for direct output to the console or other text-based interfaces.
		 * @return constexpr std::string_view The pre-generated and pre-formatted help string for the parser.
		 */
		static constexpr std::string_view getHelpString() { return help_string.view(); }

		/**
		 * @brief Parse the next option from the input source.
		 *
		 * @tparam parseNegations Whether to parse negated options. Defaults to true. If set to false, negated options will be treated as unrecognized options. Only meaningful if negated options are enabled in the parser configuration.
		 * @return ParsedOption The next parsed option, or a sentinel value indicating the end of options or an error condition.
		 */
		template <bool parseNegations = true>
		ParsedOption next() {
			if (current_index >= max_index) return ParsedOption{Sentinel::EndOfInput, "", PrefixType::NONE};

			std::string_view current = fetchCurrentArg();
			bool parse_as_nonoption_arg = all_remaining_are_nonoption_args;

			if (current == "--") {
				// After the "end-of-options" marker, all remaining arguments are treated as non-option arguments,
				// regardless of whether they start with a prefix or not. This is consistent with the behavior of getopt_long,
				// except that we return these non-option arguments as ParsedOption objects in the parsing loop,
				// rather than leaving them unprocessed in argv for the user to handle themselves.
				nextArg();
				all_remaining_are_nonoption_args = true;
				parse_as_nonoption_arg = true;
				current = fetchCurrentArg();
				if (current_index >= max_index) return ParsedOption{Sentinel::EndOfInput, "", PrefixType::NONE};
			} else if (current == "-" || current.empty()) {
				// Explicitly allow '-' as a non-option argument (specified by POSIX),
				// even if it is a valid prefix.
				// Likewise, empty arguments are treated as non-option arguments,
				// even if one of the configured prefixes is an empty string.
				parse_as_nonoption_arg = true;
			}

			std::string_view full_input = current;

			if (current_prefix_type == PrefixType::NONE) {
				// Identify the prefix:
				// The prefix being used is the longest one that matches the start of the current argument.
				for (const auto& [prefix, type] : prefixes) {
					// The prefixes array is sorted by length in descending order, so the first match will be the longest one.
					if constexpr (!parseNegations) { if (is_negated_prefix(type)) continue; }
					if (current.starts_with(prefix)) {
						current_prefix_type = type;
						current_short_option_index = prefix.length();
						break;
					}
				}
			}
			PrefixType this_prefix_type = current_prefix_type;
			current.remove_prefix(current_short_option_index); // skip the parts we already parsed in the previous iteration of this cluster of short options

			if (current.empty() && !parse_as_nonoption_arg) {
				// This is an option prefix with no option following it, which is invalid.
				nextArg();
				return ParsedOption{Sentinel::UnrecognizedOption, full_input, this_prefix_type};
			}

			if (is_short_prefix(this_prefix_type) && !parse_as_nonoption_arg) {
				char c = current[0];
				// binary search for the short option in the sorted array of short options
				auto it = std::lower_bound(short_opts.begin(), short_opts.end(), c, [](const auto& pair, char ch) { return pair.first < ch; });
				if (it == short_opts.end() || it->first != c) {
					// Unrecognized short option
					// If we're inside a short option cluster, parsing should continue with the next character in the cluster,
					// otherwise, we should move on to the next argument.
					if (current_short_option_index + 1 < full_input.length()) current_short_option_index++;
					else nextArg();
					return ParsedOption{Sentinel::UnrecognizedOption, current.substr(0, 1), this_prefix_type};
				}
				// Recognized short option
				auto shortOpt = it->first;
				std::string_view received = current.substr(0, 1); // The short option character
				ArgumentRequirement arg_req = it->second->argRequirement;
				switch (arg_req) {
					case ArgumentRequirement::NoArgument:
						if (current_short_option_index + 1 < full_input.length()) {
							// There are more short options in this cluster, so we need to continue parsing them in the next iteration
							current_short_option_index++;
						} else {
							// This was the last short option in the cluster, so we can move on to the next argument
							nextArg();
						}
						return ParsedOption{shortOpt, received, this_prefix_type};
					case ArgumentRequirement::RequiredArgument:
						// The argument is the rest of the current string, or the next argument if there is nothing left in the current string
						if (current_short_option_index + 1 < full_input.length()) {
							// The argument is the rest of the current string
							std::string_view arg = current.substr(1);
							nextArg();
							return ParsedOption{shortOpt, received, this_prefix_type, arg};
						} else {
							// The argument is the next argument, if there is one
							nextArg();
							if (current_index < max_index) {
								std::string_view arg = fetchCurrentArg();
								nextArg();
								return ParsedOption{shortOpt, received, this_prefix_type, arg};
							} else {
								// No more arguments available
								return ParsedOption{Sentinel::MissingRequiredArgument, received, this_prefix_type};
							}
						}
					case ArgumentRequirement::OptionalArgument:
						// The argument is the rest of the current string, and possibly empty.
						// It CANNOT be the next argument, a) because that would be ambiguous, and b) that would be inconsistent with getopt_long.
						std::string_view arg = current.substr(1);
						nextArg();
						return ParsedOption{shortOpt, received, this_prefix_type, arg.empty() ? std::nullopt : std::optional<std::string_view>{arg}};
				}
			} else if (is_long_prefix(this_prefix_type) && !parse_as_nonoption_arg) {
				// To replicate getopt_long's "abbreviated" behavior
				// (Long options may be abbreviated so long as they're unambiguous)
				// Firstly, the list of long-options has been pre-sorted.
				// 1. Set std::span scannable_opts = the list of long options
				// 2. Set string_view to_scan = empty
				// 3. Trim the user input string to the part before the first '=' character (if any)
				//    If the resulting string is empty, return UnrecognizedOption
				// 4. Find the lowest index in scannable_opts which starts with to_scan
				//    This can be done with a binary search
				//    If none found, return UnrecognizedOption
				// 5. Trim scannable_opts to [found index, end]
				// 6. If scannable_opts[1] also starts with to_scan, and scannable_opts[0] is not an EXACT match, return UnrecognizedOption (ambiguous)
				//    (At this point, scannable_opts[0] is guaranteed to start with to_scan, so we don't need to check that)

				std::span<const std::pair<std::string_view, const OptionView*>> scannable_opts(long_opts.data(), long_opts.size());
				std::size_t equal_pos = current.find('=');
				std::string_view to_scan = current.substr(0, equal_pos == std::string_view::npos ? current.size() : equal_pos);
				if (to_scan.empty()) {
					// Empty long option, invalid
					nextArg();
					return ParsedOption{Sentinel::UnrecognizedOption, current, this_prefix_type};
				}
				auto it = std::lower_bound(scannable_opts.begin(), scannable_opts.end(), to_scan, [](const auto& pair, std::string_view sv) { return pair.first < sv; });
				if (it == scannable_opts.end() || !it->first.starts_with(to_scan)) {
					// Unrecognized long option
					nextArg();
					return ParsedOption{Sentinel::UnrecognizedOption, to_scan, this_prefix_type};
				}
				scannable_opts = std::span<const std::pair<std::string_view, const OptionView*>>(it, scannable_opts.end());
				if (scannable_opts[0].first != to_scan && scannable_opts.size() > 1 && scannable_opts[1].first.starts_with(to_scan)) {
					// Ambiguous long option
					nextArg();
					return ParsedOption{Sentinel::UnrecognizedOption, to_scan, this_prefix_type};
				}

				// Now we know exactly which option was specified, and we can parse its argument (if any) according to its ArgumentRequirement.
				ArgumentRequirement arg_req = scannable_opts[0].second->argRequirement;
				switch (arg_req) {
					case ArgumentRequirement::NoArgument:
						if (!current.substr(to_scan.size()).empty()) {
							// There is extra stuff after the long option, which is invalid.
							nextArg();
							return ParsedOption{Sentinel::UnrecognizedOption, current, this_prefix_type};
						}
						nextArg();
						return ParsedOption{scannable_opts[0].second->shortOption, to_scan, this_prefix_type};
					case ArgumentRequirement::RequiredArgument:
						if (current.size() > to_scan.size() && current[to_scan.size()] == '=') {
							// The argument is the rest of the current string after the '='
							std::string_view arg = current.substr(to_scan.size() + 1);
							nextArg();
							return ParsedOption{scannable_opts[0].second->shortOption, to_scan, this_prefix_type, arg};
						} else {
							// The argument is the next argument, if there is one
							nextArg();
							if (current_index < max_index) {
								std::string_view arg = fetchCurrentArg();
								nextArg();
								return ParsedOption{scannable_opts[0].second->shortOption, to_scan, this_prefix_type, arg};
							} else {
								// No more arguments available
								return ParsedOption{Sentinel::MissingRequiredArgument, to_scan, this_prefix_type};
							}
						}
					case ArgumentRequirement::OptionalArgument:
						if (current.size() > to_scan.size() && current[to_scan.size()] == '=') {
							// The argument is the rest of the current string after the '=' (possibly empty)
							std::string_view arg = current.substr(to_scan.size() + 1);
							nextArg();
							return ParsedOption{scannable_opts[0].second->shortOption, to_scan, this_prefix_type, arg};
						} else {
							// There is no argument, and it cannot be the next argument, so we just return the option with no argument.
							nextArg();
							return ParsedOption{scannable_opts[0].second->shortOption, to_scan, this_prefix_type, std::nullopt};
						}
				}
			} else {
				// Non-option argument
				nextArg();
				return ParsedOption{Sentinel::NonOptionArgument, {}, PrefixType::NONE, full_input};
			}
			nextArg();
			throw std::logic_error("Unreachable code reached in OptionParser::next(). This indicates a bug in the parser implementation.");
		}

		/**
		 * @brief Get the remaining unparsed arguments.
		 * This function returns the remaining unparsed arguments in the same format as the input source was set.
		 * If the input source was set with argc/argv, it returns a std::pair<int, const char* const*> (the new argc and argv).
		 * If the input source was set with std::span<const char* const>, it returns a std::span<const char* const> of the remaining arguments.
		 * If the input source was set with std::span<const std::string_view>, it returns a std::span<const std::string_view> of the remaining arguments.
		 * @tparam T The type of the return value, which must match the type of the input source.
		 * @return T The remaining unparsed arguments in the same format as the input source was set.
		 * @throws std::logic_error if the input source was not set or if the type T does not match the type of the input source.
		 */
		template <class T>
		requires
			std::is_same_v<T, std::pair<int, const char* const*>>
			|| std::is_same_v<T, std::span<const char* const>>
			|| std::is_same_v<T, std::span<const std::string_view>>
		T getRemainingArgs() const {
			if constexpr (std::is_same_v<T, std::pair<int, const char* const*>>) {
				if (std::holds_alternative<std::pair<int, const char* const*>>(input_source)) {
					auto [argc, argv] = std::get<std::pair<int, const char* const*>>(input_source);
					return {static_cast<int>(argc - current_index), argv + current_index};
				}
				throw std::logic_error("Cannot return remaining args as std::pair<int, const char* const*> because the input source was not set as such.");
			}
			if constexpr (std::is_same_v<T, std::span<const char* const>>) {
				if (std::holds_alternative<std::span<const char* const>>(input_source)) {
					auto args = std::get<std::span<const char* const>>(input_source);
					return args.subspan(current_index);
				}
				throw std::logic_error("Cannot return remaining args as std::span<const char* const> because the input source was not set as such.");
			}
			if constexpr (std::is_same_v<T, std::span<const std::string_view>>) {
				if (std::holds_alternative<std::span<const std::string_view>>(input_source)) {
					auto args = std::get<std::span<const std::string_view>>(input_source);
					return args.subspan(current_index);
				}
				throw std::logic_error("Cannot return remaining args as std::span<const std::string_view> because the input source was not set as such.");
			}
			throw std::logic_error("Unreachable code reached in OptionParser::getRemainingArgs(). This indicates a bug in the parser implementation.");
		}
	private:
		using InputSource = std::variant<
			std::pair<int, const char* const*>,
			std::span<const char* const>,
			std::span<const std::string_view>,
			std::monostate
		>;
		InputSource input_source = std::monostate{};
		std::size_t max_index = 0;
		std::size_t current_index = 0;
		std::size_t current_short_option_index = 0; // For iterating through clusters of short options
		PrefixType current_prefix_type = PrefixType::NONE;
		bool all_remaining_are_nonoption_args = false;

		void calculateMaxIndex() {
			if (std::holds_alternative<std::pair<int, const char* const*>>(input_source)) {
				max_index = std::get<std::pair<int, const char* const*>>(input_source).first;
			} else if (std::holds_alternative<std::span<const char* const>>(input_source)) {
				max_index = std::get<std::span<const char* const>>(input_source).size();
			} else if (std::holds_alternative<std::span<const std::string_view>>(input_source)) {
				max_index = std::get<std::span<const std::string_view>>(input_source).size();
			} else {
				max_index = 0;
			}
		}

		std::string_view fetchCurrentArg() const {
			if (current_index >= max_index) return "";
			if (std::holds_alternative<std::pair<int, const char* const*>>(input_source)) {
				return std::string_view(std::get<std::pair<int, const char* const*>>(input_source).second[current_index]);
			}
			if (std::holds_alternative<std::span<const char* const>>(input_source)) {
				return std::string_view(std::get<std::span<const char* const>>(input_source)[current_index]);
			}
			if (std::holds_alternative<std::span<const std::string_view>>(input_source)) {
				return std::get<std::span<const std::string_view>>(input_source)[current_index];
			}
			return "";
		}

		void clearState() {
			current_index = 0;
			max_index = 0;
			all_remaining_are_nonoption_args = false;
			current_short_option_index = 0;
			current_prefix_type = PrefixType::NONE;
		}
		void nextArg() {
			current_index++;
			current_short_option_index = 0;
			current_prefix_type = PrefixType::NONE;
		}

		static constexpr std::size_t N = sizeof...(Options);
		using OptionArray = std::array<OptionView, N>;

		static constexpr OptionArray options = OptionArray{{
			OptionView{
				Options::shortOption,
				Options::longOption.view(),
				Options::descriptionText.view(),
				Options::argRequirement,
				Options::argumentPlaceholder.view()
			}...
		}};

		static_assert([]() constexpr {
			for (std::size_t i = 0; i < N; i++) {
				for (std::size_t j = i + 1; j < N; j++) {
					if (options[i].shortOption == options[j].shortOption) return false;
					if (!options[i].longOption.empty() && options[i].longOption == options[j].longOption) return false;
				}
			}
			return true;
		}(), "Duplicate option strings found in the provided options. Each option must have unique short and long option strings.");

		static constexpr std::string generateHelpString_stdstring() {
			/*
			Format:
			  -o, --output <arg>    Description wrapped
			                        at column 80 and
                                    aligned with others
			  -x[optional_arg]      Etc
			  --long-only[=opt_arg] Etc
			*/
			std::string result;

			// Calculate the longest label length for alignment
			// (i.e., each label will be padded with spaces to this length before the description is printed)
			const std::size_t longest_label_length = []() consteval {
				std::size_t max_length = 0;
				for (const auto& opt : options) {
					std::size_t length = opt.generateHelpStringLabel(config::short_option_prefix.view(), config::long_option_prefix.view()).length();
					if (length > max_length) max_length = length;
				}
				return max_length;
			}();

			// If the labels themselves take up the entire line (80 columns),
			// then the descriptions should be printed on the lines following the labels,
			// indented with 4 spaces instead of 2
			bool print_descriptions_on_new_lines = longest_label_length + 2 + 1 >= 64;
			// +2 for the "  " before the label, +1 for at least one space before the description
			// and an arbitrary minimum "description line length."
			const std::size_t description_column = print_descriptions_on_new_lines ? 4 : longest_label_length + 1;

			for (const auto& opt : options) {
				auto label = opt.generateHelpStringLabel(config::short_option_prefix.view(), config::long_option_prefix.view());
				result += "  ";
				result += label;
				std::size_t column = label.length();
				if (print_descriptions_on_new_lines) {
					result += '\n';
					column = 0;
				}
				while (column++ < description_column) result += ' ';
				auto description_lines = opt.formatDescriptionLines(description_column);
				result += description_lines[0];
				for (std::size_t i = 1; i < description_lines.size(); i++) {
					result += "\n  ";
					result += std::string(description_column, ' ');
					result += description_lines[i];
				}
				result += '\n';
			}

			return result;
		}

		static constexpr std::size_t help_string_length = generateHelpString_stdstring().length();
		static constexpr Helpers::FixedString<help_string_length> help_string = []() consteval {
			Helpers::FixedString<help_string_length> fs;
			fs.append(generateHelpString_stdstring());
			return fs;
		}();

		static constexpr std::size_t number_of_short_options = []() consteval {
			std::size_t count = 0;
			for (const auto& opt : options) {
				if (opt.canBeParsedByShortOption()) count++;
			}
			return count;
		}();

		static constexpr std::size_t number_of_long_options = []() consteval {
			std::size_t count = 0;
			for (const auto& opt : options) {
				if (opt.canBeParsedByLongOption()) count++;
			}
			return count;
		}();

		static constexpr std::array<std::pair<char, const OptionView*>, number_of_short_options> short_opts = []() consteval {
			std::array<std::pair<char, const OptionView*>, number_of_short_options> arr{};
			std::size_t index = 0;
			for (const auto& opt : options) {
				if (opt.canBeParsedByShortOption()) {
					arr[index++] = {static_cast<char>(opt.shortOption), &opt};
				}
			}
			std::sort(arr.begin(), arr.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			return arr;
		}();

		static constexpr std::array<std::pair<std::string_view, const OptionView*>, number_of_long_options> long_opts = []() consteval {
			std::array<std::pair<std::string_view, const OptionView*>, number_of_long_options> arr{};
			std::size_t index = 0;
			for (const auto& opt : options) {
				if (opt.canBeParsedByLongOption()) {
					arr[index++] = {opt.longOption, &opt};
				}
			}
			std::sort(arr.begin(), arr.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
			return arr;
		}();

		static constexpr std::size_t number_of_prefixes = config::negated_options_enabled ? 4 : 2;

		static constexpr std::array<std::pair<std::string_view, PrefixType>, number_of_prefixes> prefixes = []() consteval {
			std::array<std::pair<std::string_view, PrefixType>, number_of_prefixes> arr{};
			arr[0] = {config::short_option_prefix.view(), PrefixType::SHORT};
			arr[1] = {config::long_option_prefix.view(), PrefixType::LONG};
			if constexpr (config::negated_options_enabled) {
				arr[2] = {config::negated_short_option_prefix.view(), PrefixType::NEGATED_SHORT};
				arr[3] = {config::negated_long_option_prefix.view(), PrefixType::NEGATED_LONG};
			}
			std::sort(arr.begin(), arr.end(), [](const auto& a, const auto& b) { return a.first.length() > b.first.length(); }); // Sort by length descending
			return arr;
		}();

		// DFA helpers:
		// Though these are not used for parsing, they're useful for constexpr verifying that the parser is unambiguous.
		// They *could* be used for parsing, and would be much faster than the getopt-style parsing, but:
		// 1. That would require removing the components which use heap allocations,
		//    so that these could be constructed at compile-time and merely REFERENCED at runtime,
		//    which is certainly possible but would be complex, and
		// 2. ... Is CLI option parsing really "the bottleneck" for any application's performance?
		//    Not that we should be OK with a slow parser, but surely "no slower than getopt" is fine, right?
		// At any rate, we can leave that optimization to a future revision.

		struct ShortOptDFA {
			struct State {
				enum class Kind : std::uint8_t {
					MatchingPrefix,
					Scanning,
					AfterFlag,
					AfterArgumentTaker,
					Dead,
				} kind = Kind::Dead;
				std::size_t prefix_position = 0; // Only meaningful when kind == matchingprefix
				friend bool operator==(const State&, const State&) = default;
			};

			std::string_view prefix;
			std::vector<char> flags; // options taking no argument
			std::vector<char> argument_takers; // options taking an argument

			constexpr State start() const {
				if (prefix.empty()) return State{State::Kind::Scanning};
				return State{State::Kind::MatchingPrefix, 0};
			}

			constexpr bool isAccepting(const State& s) const {
				return s.kind == State::Kind::AfterFlag || s.kind == State::Kind::AfterArgumentTaker;
			}

			constexpr bool isDead(const State& s) const {
				return s.kind == State::Kind::Dead;
			}

			constexpr State step(const State& s, char c) const {
				switch (s.kind) {
					case State::Kind::Dead:
					case State::Kind::AfterArgumentTaker:
						return s; // absorb everything
					case State::Kind::MatchingPrefix:
						if (c != prefix[s.prefix_position]) return State{State::Kind::Dead};
						if (s.prefix_position + 1 == prefix.size()) return State{State::Kind::Scanning};
						return State{State::Kind::MatchingPrefix, s.prefix_position + 1};
					case State::Kind::Scanning:
					case State::Kind::AfterFlag:
						if (Helpers::vector_contains(argument_takers, c)) return State{State::Kind::AfterArgumentTaker};
						if (Helpers::vector_contains(flags, c)) return State{State::Kind::AfterFlag};
						return State{State::Kind::Dead};
				}
				return State{State::Kind::Dead}; // Probably needlessly defensive
			}
		};

		struct LongOptTrie {
			using NodeIndex = std::size_t;
			struct Node {
				std::vector<std::pair<char, NodeIndex>> children;
				bool is_complete_option = false; // "--name" itself matches
				bool accepts_any_suffix = false; // "--name=" + anything matches
			};

			using State = NodeIndex; // Yes, there are as many states as there are nodes in the trie.
			static constexpr State kDead = static_cast<State>(-1);

			std::vector<Node> nodes{1}; // root = node 0

			constexpr State start() const { return 0; }

			constexpr bool isAccepting(State s) const {
				if (s == kDead) return false;
				return nodes[s].is_complete_option || nodes[s].accepts_any_suffix;
			}

			constexpr bool isDead(State s) const { return s == kDead; }

			constexpr State step(State s, char c) const {
				if (s == kDead) return kDead;
				if (nodes[s].accepts_any_suffix) return s; // absorb
				auto it = std::ranges::find_if(nodes[s].children, [c](const auto& pair) { return pair.first == c; });
				if (it != nodes[s].children.end()) return it->second;
				return kDead;
			}

			constexpr NodeIndex findOrCreateNodeFor(std::string_view path) {
				NodeIndex current = 0;
				for (char c : path) {
					//auto it = nodes[current].children.find_if([c](const auto& pair) { return pair.first == c; });
					auto it = std::ranges::find_if(nodes[current].children, [c](const auto& pair) { return pair.first == c; });
					if (it != nodes[current].children.end()) {
						current = it->second;
						continue;
					}
					NodeIndex newly_created = nodes.size();
					nodes.emplace_back();
					nodes[current].children.emplace_back(c, newly_created);
					current = newly_created;
				}
				return current;
			}

			constexpr void registerOption(
				std::string_view prefix, std::string_view name, bool takes_argument
			) {
				std::string full_option;
				full_option.reserve(prefix.size() + name.size() + 1); // +1 for '=' if takes_argument
				for (char c : prefix) full_option += c;
				for (char c : name) full_option += c;
				// The above absurd construction is to accommodate clang/llvm,
				// which for some reason declares that the std::string constructor from std::string_view is not constexpr, even though it is.
				// Oddly enough, it has no problem with constructing a std::string by iterating over the same std::string_view. Fine.
				// Incidentally, libstdc++'s implementation has no such problem.
				auto idx = findOrCreateNodeFor(full_option);
				nodes[idx].is_complete_option = true;
				if (takes_argument) {
					full_option += "=";
					auto eq_idx = findOrCreateNodeFor(full_option);
					nodes[eq_idx].accepts_any_suffix = true;
				}
			}
		};

		template <class MachineA, class MachineB>
		static constexpr bool some_token_is_accepted_by_both(
			const MachineA& a, const MachineB& b,
			const std::string& alphabet
		) {
			using StateA = typename MachineA::State;
			using StateB = typename MachineB::State;
			using Pair   = std::pair<StateA, StateB>;

			std::vector<Pair> visited;
			std::vector<Pair> frontier; // used as a queue

			Pair start{a.start(), b.start()};
			visited.push_back(start);
			frontier.push_back(start);

			while (!frontier.empty()) {
				Pair current = frontier.front();
				frontier.erase(frontier.begin());

				if (a.isAccepting(current.first) && b.isAccepting(current.second)) return true; // some token is in both languages

				for (char c : alphabet) {
					StateA next_a = a.step(current.first, c);
					if (a.isDead(next_a)) continue;
					StateB next_b = b.step(current.second, c);
					if (b.isDead(next_b)) continue;
					Pair next{next_a, next_b};
					if (!Helpers::vector_contains(visited, next)) {
						visited.push_back(next);
						frontier.push_back(next);
					}
				}
			}
			return false;
		}

		static constexpr bool verify_no_ambiguity() {
			std::vector<ShortOptDFA> short_machines;
			std::vector<LongOptTrie> long_machines;

			auto build_short = [&](std::string_view prefix) {
				ShortOptDFA m;
				m.prefix = prefix;
				for (const auto& opt : options) {
					if (!opt.canBeParsedByShortOption()) continue;
					bool takes_arg = opt.argRequirement != ArgumentRequirement::NoArgument;
					(takes_arg ? m.argument_takers : m.flags).push_back(opt.shortOption);
				}
				short_machines.push_back(m);
			};

			auto build_long = [&](std::string_view prefix) {
				LongOptTrie m;
				for (const auto& opt : options) {
					if (!opt.canBeParsedByLongOption()) continue;
					bool takes_arg = opt.argRequirement != ArgumentRequirement::NoArgument;
					m.registerOption(prefix, opt.longOption, takes_arg);
				}
				long_machines.push_back(m);
			};

			build_short(config::short_option_prefix.view());
			build_long(config::long_option_prefix.view());
			if constexpr (config::negated_options_enabled) {
				build_short(config::negated_short_option_prefix.view());
				build_long(config::negated_long_option_prefix.view());
			}

			// Alphabet: every character that drives a non-dead transition
			std::string alphabet;
			auto add_char = [&alphabet](char c) {
				if (!Helpers::string_contains(alphabet, c)) alphabet.push_back(c);
			};
			for (char c : config::short_option_prefix.view()) add_char(c);
			for (char c : config::long_option_prefix.view()) add_char(c);
			if constexpr (config::negated_options_enabled) {
				for (char c : config::negated_short_option_prefix.view()) add_char(c);
				for (char c : config::negated_long_option_prefix.view()) add_char(c);
			}
			for (const auto& opt : options) {
				if (opt.canBeParsedByShortOption()) add_char(opt.shortOption);
				if (opt.canBeParsedByLongOption()) {
					for (char c : opt.longOption) add_char(c);
					if (opt.argRequirement != ArgumentRequirement::NoArgument) add_char('=');
				}
			}

			// Check for ambiguity between every pair of machines
			for (const auto& s : short_machines) {
				for (const auto& l : long_machines) {
					if (some_token_is_accepted_by_both(s, l, alphabet)) return false;
				}
			}

			for (std::size_t i = 0; i < short_machines.size(); ++i) {
				for (std::size_t j = i + 1; j < short_machines.size(); ++j) {
					if (some_token_is_accepted_by_both(short_machines[i], short_machines[j], alphabet)) return false;
				}
			}

			for (std::size_t i = 0; i < long_machines.size(); ++i) {
				for (std::size_t j = i + 1; j < long_machines.size(); ++j) {
					if (some_token_is_accepted_by_both(long_machines[i], long_machines[j], alphabet)) return false;
				}
			}

			return true;
		}

		static_assert(verify_no_ambiguity(), "Ambiguous option definitions detected. Some options can be parsed in multiple ways.");
		// TODO(@rail5): C++26 allows dynamic messages in static_assert
		// upgrading to C++26 would allow us to print exactly what the ambiguity is.
};

} // namespace GXGetOpt

#endif // GXGETOPT_H_
