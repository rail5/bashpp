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
};

constexpr std::vector<std::string> formatTextLines(std::string_view text, std::size_t startColumn, std::size_t maxWidth) {
	if (startColumn >= maxWidth) throw std::invalid_argument("Text start column must be less than the maximum width.");

	std::vector<std::string> lines;
	std::string currentLine;
	std::size_t currentColumn = startColumn;
	const std::size_t lineCapacity = maxWidth - startColumn;

	auto pushCurrentLine = [&]() {
		lines.push_back(currentLine);
		currentLine.clear();
		currentColumn = startColumn;
	};

	auto getNextWordOrNewline = [&](std::size_t start) -> std::pair<std::string_view, std::size_t> {
		std::size_t index = start;
		while (index < text.length() && is_whitespace_but_not_newline(text[index])) index++;
		if (index >= text.length()) return {std::string_view(), index};
		if (text[index] == '\n') return {text.substr(index, 1), index + 1};
		const std::size_t wordStart = index;
		while (index < text.length() && !is_whitespace(text[index])) index++;
		return {text.substr(wordStart, index - wordStart), index};
	};

	std::size_t index = 0;
	while (index < text.length()) {
		auto [word, nextIndex] = getNextWordOrNewline(index);
		if (word.empty()) break;
		if (word == "\n") {
			pushCurrentLine();
			index = nextIndex;
			continue;
		}

		const std::size_t remainingSpace = maxWidth - currentColumn;
		if (word.length() <= lineCapacity) {
			const std::size_t requiredSpace = word.length() + (currentLine.empty() ? 0 : 1);
			if (requiredSpace > remainingSpace) pushCurrentLine();
			if (!currentLine.empty()) {
				currentLine += ' ';
				currentColumn++;
			}
			for (char character : word) currentLine += character;
			currentColumn += word.length();
		} else {
			// Preserve the separator before the word. If the remaining width
			// cannot fit a space, a character, and a possible hyphen, wrap first.
			if (!currentLine.empty()) {
				if (remainingSpace < 3) {
					pushCurrentLine();
				} else {
					currentLine += ' ';
					currentColumn++;
				}
			}

			std::size_t wordOffset = 0;
			while (wordOffset < word.length()) {
				const std::size_t available = maxWidth - currentColumn;
				const std::size_t remainingWord = word.length() - wordOffset;
				if (available == 1) {
					// A one-column line cannot hold both a character and a hyphen.
					currentLine += word[wordOffset++];
					currentColumn++;
					if (wordOffset < word.length()) pushCurrentLine();
					continue;
				}

				std::size_t chunkLength = std::min(available - 1, remainingWord);
				for (std::size_t i = 0; i < chunkLength; i++) currentLine += word[wordOffset + i];
				wordOffset += chunkLength;
				currentColumn += chunkLength;
				if (wordOffset < word.length() && currentLine.back() != '-') {
					currentLine += '-';
					currentColumn++;
				}
				if (wordOffset < word.length()) pushCurrentLine();
			}
		}
		index = nextIndex;
	}

	if (!currentLine.empty()) lines.push_back(currentLine);
	return lines;
}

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

/**
 * @brief Represents, for an individual option, whether that option can be negated (e.g., with a "+" or "no-" prefix).
 */
enum class Negatability : std::uint8_t {
	Negatable = 0,
	NotNegatable = 1,
};

static constexpr Negatability Negatable = Negatability::Negatable;
static constexpr Negatability NotNegatable = Negatability::NotNegatable;

using ShortOpt = std::int32_t;

/**
 * @brief A compile-time option definition
 *
 * @tparam short_opt The short option character, or otherwise a unique *non-negative* integer value to identify the option. Negative values are reserved for sentinels.
 * @tparam long_opt The long option string, or an empty string if no long option is desired. Must not contain the long argument separator character (default is '=').
 * @tparam description The description of the option, used for help text.
 * @tparam arg_requirement The requirement of an argument for the option. Can be NoArgument, RequiredArgument, or OptionalArgument.
 * @tparam placeholder_text The placeholder text for the argument, used for help text. Defaults to "arg".
 * @tparam can_be_negated Whether this option is allowed to be specified with a negated prefix (such as "+" or "no-"). Defaults to Negatable. Only meaningful if the parser configuration has negations enabled.
 */
template <
	ShortOpt short_opt,
	Helpers::FixedString long_opt,
	Helpers::FixedString description,
	ArgumentRequirement arg_requirement = NoArgument,
	Helpers::FixedString placeholder_text = "arg",
	Negatability can_be_negated = Negatable
>
struct Option {
	static constexpr auto shortOption = short_opt;
	static constexpr auto longOption = long_opt;
	static constexpr auto descriptionText = description;
	static constexpr auto argumentPlaceholder = placeholder_text;
	static constexpr ArgumentRequirement argRequirement = arg_requirement;
	static constexpr bool isNegatable = can_be_negated == Negatability::Negatable;

	static constexpr bool canBeParsedByShortOption() { return shortOption >= 33 && shortOption <= 126; } // Printable (non-whitespace) ASCII range
	static constexpr bool canBeParsedByLongOption() { return !longOption.empty(); }

	static_assert(canBeParsedByShortOption() || canBeParsedByLongOption(), "Option must have at least one parseable short or long option.");
	static_assert(shortOption >= 0, "Short option must be non-negative. Negative values are reserved for sentinels.");
};

/**
 * @brief Special sentinel values for ParsedOption::shortOption to indicate special cases.
 */
enum Sentinel : std::int8_t {
	NonOptionArgument = -1, ///< Indicates that the parsed token is a non-option argument (positional argument).
	EndOfInput = -2, ///< Indicates that the parser has reached the end of the input arguments.
	MissingRequiredArgument = -3, ///< Indicates that the parsed option is missing a required argument.
	UnrecognizedOption = -4, ///< Indicates that the parsed token is an unrecognized option (not defined in the parser configuration).
	DisallowedNegation = -5, ///< Indicates that the parsed option is not allowed to be negated, but was specified with a negated prefix.
};

template <class T>
concept option_like = requires {
	std::remove_cvref_t<T>::shortOption;
	std::remove_cvref_t<T>::longOption;
	std::remove_cvref_t<T>::descriptionText;
	std::remove_cvref_t<T>::argumentPlaceholder;
	std::remove_cvref_t<T>::argRequirement;
	std::remove_cvref_t<T>::isNegatable;
};

struct OptionView {
	ShortOpt shortOption = '\0';
	std::string_view longOption;
	std::string_view description;
	ArgumentRequirement argRequirement = ArgumentRequirement::NoArgument;
	std::string_view argumentPlaceholder;
	bool isNegatable = true;

	constexpr bool canBeParsedByShortOption() const { return shortOption >= 33 && shortOption <= 126; } // Printable (non-whitespace) ASCII range
	constexpr bool canBeParsedByLongOption() const { return !longOption.empty(); }

	constexpr OptionView() noexcept = default;
	constexpr OptionView(option_like auto&& option) noexcept
		: shortOption(option.shortOption),
		longOption(option.longOption),
		description(option.descriptionText),
		argRequirement(option.argRequirement),
		argumentPlaceholder(option.argumentPlaceholder),
		isNegatable(option.isNegatable) {}
	constexpr OptionView(ShortOpt short_opt, std::string_view long_opt, std::string_view desc, ArgumentRequirement arg_req, std::string_view placeholder, bool negatable) noexcept
		: shortOption(short_opt),
		longOption(long_opt),
		description(desc),
		argRequirement(arg_req),
		argumentPlaceholder(placeholder),
		isNegatable(negatable) {}

	constexpr std::string generateHelpStringLabel(std::string_view shortopt_prefix, std::string_view longopt_prefix, char long_argument_separator) const {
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
		Obviously substitute the actual user-defined prefixes and long argument separator character for the above examples.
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
			if (canBeParsedByLongOption()) label += long_argument_separator;
			label += argumentPlaceholder;
			label += ']';
		}
		return label;
	}

	constexpr std::vector<std::string> formatDescriptionLines(std::size_t startColumn, std::size_t maxWidth = 78) const {
		return Helpers::formatTextLines(description, startColumn, maxWidth);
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
		ParsedOption(ShortOpt shortOpt, std::string_view receivedOpt, std::string_view receivedPrefix, PrefixType prefix, std::optional<std::string_view> arg = std::nullopt) noexcept
			: shortOption(shortOpt), receivedOption(receivedOpt), receivedPrefix(receivedPrefix), argument(arg), prefixType(prefix) {}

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
		 * @brief Get the prefix string which preceded this option, if any.
		 *
		 * @return std::string_view The prefix string that preceded this option, or an empty string if no prefix was present.
		 */
		std::string_view getParsedPrefixString() const { return receivedPrefix; }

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
		bool isDisallowedNegation() const { return shortOption == Sentinel::DisallowedNegation; }

		operator bool() const { return !isEndOfInput(); }
	private:
		/// @brief The unique ShortOpt that identifies this option.
		ShortOpt shortOption;
		/// @brief The actual option string that was parsed, which may have been the short option or the long option. This is a view into the original input argv element, and does not include any prefix or argument.
		std::string_view receivedOption;
		/// @brief The prefix provided for this option. This is a view into the original input argv element, and does not include any argument.
		std::string_view receivedPrefix;
		/// @brief The argument received for this option, if any.
		std::optional<std::string_view> argument;
		/// @brief The prefix type that was used to parse this option, indicating whether it was a shortopt/longopt, and whether it was negated.
		PrefixType prefixType = PrefixType::NONE;
};

template <Helpers::FixedString text>
struct HelpText {
	static constexpr auto help_text = text;
};

struct HelpTextView {
	std::string_view help_text;

	constexpr std::vector<std::string> formatHelpTextLines(std::size_t maxWidth = 78) const {
		return Helpers::formatTextLines(help_text, 0, maxWidth);
	}
};

template <class T>
concept helptext_like = requires {
	std::remove_cvref_t<T>::help_text;
};

template <class T>
concept option_or_helptext_like = option_like<T> || helptext_like<T>;

/**
 * @brief Configuration for the OptionParser, specifying:
 * - The prefixes for short and long options, as well as whether negated options are enabled and their prefixes
 * - The character that separates long options from attached arguments (default is '=') [does not affect cases where the argument follows in the next argv element]
 *
 * @tparam ShortPrefix The prefix for short options (default is "-").
 * @tparam LongPrefix The prefix for long options (default is "--").
 * @tparam negatedOptionsEnabled Whether negated options are enabled (default is false).
 * @tparam negated_ShortPrefix The prefix for negated short options (default is "+").
 * @tparam negated_LongPrefix The prefix for negated long options (default is "++").
 * @tparam LongArgumentSeparator The character that separates long options from attached arguments (default is '=').
 */
template <
	Helpers::FixedString ShortPrefix = "-",
	Helpers::FixedString LongPrefix = "--",
	bool negatedOptionsEnabled = false,
	Helpers::FixedString negated_ShortPrefix = "+",
	Helpers::FixedString negated_LongPrefix = "++",
	char LongArgumentSeparator = '='
>
struct ParserCFG {
	static constexpr auto short_option_prefix = ShortPrefix;
	static constexpr auto long_option_prefix = LongPrefix;
	static constexpr bool negated_options_enabled = negatedOptionsEnabled;
	static constexpr auto negated_short_option_prefix = negated_ShortPrefix;
	static constexpr auto negated_long_option_prefix = negated_LongPrefix;
	static constexpr auto long_argument_separator = LongArgumentSeparator;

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

	static_assert(long_argument_separator >= 33 && long_argument_separator <= 126, "Long argument separator must be a printable (non-whitespace) ASCII character.");
};

template <class T>
concept parser_cfg_like = requires {
	std::remove_cvref_t<T>::short_option_prefix;
	std::remove_cvref_t<T>::long_option_prefix;
	std::remove_cvref_t<T>::negated_options_enabled;
	std::remove_cvref_t<T>::negated_short_option_prefix;
	std::remove_cvref_t<T>::negated_long_option_prefix;
	std::remove_cvref_t<T>::long_argument_separator;
};

/**
 * @brief A command-line option parser with compile-time configuration and option definitions.
 *
 * @tparam config The configuration for the parser, specifying option prefixes and negation behavior.
 * @tparam Options The compile-time option definitions that the parser recognizes.
 */
template <parser_cfg_like config, option_or_helptext_like... OptionsAndHelpText>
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
		 *  - Lines wrap at column 78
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
			// TODO(@rail5): Clean this mess up. It's *correct*, but not readable.
			if (current_index >= max_index) return ParsedOption{Sentinel::EndOfInput, {}, {}, PrefixType::NONE};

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
				if (current_index >= max_index) return ParsedOption{Sentinel::EndOfInput, {}, {}, PrefixType::NONE};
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
						current_option_prefix = current.substr(0, current_short_option_index);
						break;
					}
				}
			}
			std::string_view received_prefix = current_option_prefix;
			PrefixType this_prefix_type = current_prefix_type;
			current.remove_prefix(current_short_option_index); // skip the parts we already parsed in the previous iteration of this cluster of short options

			if (current.empty() && !parse_as_nonoption_arg) {
				// This is an option prefix with no option following it, which is invalid.
				nextArg();
				return ParsedOption{Sentinel::UnrecognizedOption, {}, received_prefix, this_prefix_type};
			}

			auto make_option_result = [this_prefix_type, received_prefix](
				const OptionView* recognized_option,
				std::string_view actual_input,
				std::optional<std::string_view> arg = std::nullopt
			) -> ParsedOption {
				if constexpr (parseNegations) {
					if (is_negated_prefix(this_prefix_type) && !recognized_option->isNegatable) {
						// The option is not allowed to be negated, but was specified with a negated prefix.
						return ParsedOption{Sentinel::DisallowedNegation, actual_input, received_prefix, this_prefix_type};
					}
				}
				return ParsedOption{recognized_option->shortOption, actual_input, received_prefix, this_prefix_type, arg};
			};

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
					return ParsedOption{Sentinel::UnrecognizedOption, current.substr(0, 1), received_prefix, this_prefix_type};
				}
				// Recognized short option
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
						return make_option_result(it->second, received);
					case ArgumentRequirement::RequiredArgument:
						// The argument is the rest of the current string, or the next argument if there is nothing left in the current string
						if (current_short_option_index + 1 < full_input.length()) {
							// The argument is the rest of the current string
							std::string_view arg = current.substr(1);
							nextArg();
							return make_option_result(it->second, received, arg);
						} else {
							// The argument is the next argument, if there is one
							nextArg();
							if (current_index < max_index) {
								std::string_view arg = fetchCurrentArg();
								nextArg();
								return make_option_result(it->second, received, arg);
							} else {
								// No more arguments available
								return ParsedOption{Sentinel::MissingRequiredArgument, received, received_prefix, this_prefix_type};
							}
						}
					case ArgumentRequirement::OptionalArgument:
						// The argument is the rest of the current string, and possibly empty.
						// It CANNOT be the next argument, a) because that would be ambiguous, and b) that would be inconsistent with getopt_long.
						std::string_view arg = current.substr(1);
						nextArg();
						return make_option_result(it->second, received, arg.empty() ? std::nullopt : std::optional<std::string_view>{arg});
				}
			} else if (is_long_prefix(this_prefix_type) && !parse_as_nonoption_arg) {
				// To replicate getopt_long's "abbreviated" behavior
				// (Long options may be abbreviated so long as they're unambiguous)
				// Firstly, the list of long-options has been pre-sorted.
				// 1. Set std::span scannable_opts = the list of long options
				// 2. Set string_view to_scan = empty
				// 3. Trim the user input string to the part before the first long_argument_separator character (if any)
				//    If the resulting string is empty, return UnrecognizedOption
				// 4. Find the lowest index in scannable_opts which starts with to_scan
				//    This can be done with a binary search
				//    If none found, return UnrecognizedOption
				// 5. Trim scannable_opts to [found index, end]
				// 6. If scannable_opts[1] also starts with to_scan, and scannable_opts[0] is not an EXACT match, return UnrecognizedOption (ambiguous)
				//    (At this point, scannable_opts[0] is guaranteed to start with to_scan, so we don't need to check that)

				std::span<const std::pair<std::string_view, const OptionView*>> scannable_opts(long_opts.data(), long_opts.size());
				std::size_t equal_pos = current.find(config::long_argument_separator);
				std::string_view to_scan = current.substr(0, equal_pos == std::string_view::npos ? current.size() : equal_pos);
				if (to_scan.empty()) {
					// Empty long option, invalid
					nextArg();
					return ParsedOption{Sentinel::UnrecognizedOption, {}, received_prefix, this_prefix_type};
				}
				auto it = std::lower_bound(scannable_opts.begin(), scannable_opts.end(), to_scan, [](const auto& pair, std::string_view sv) { return pair.first < sv; });
				if (it == scannable_opts.end() || !it->first.starts_with(to_scan)) {
					// Unrecognized long option
					nextArg();
					return ParsedOption{Sentinel::UnrecognizedOption, to_scan, received_prefix, this_prefix_type};
				}
				scannable_opts = std::span<const std::pair<std::string_view, const OptionView*>>(it, scannable_opts.end());
				if (scannable_opts[0].first != to_scan && scannable_opts.size() > 1 && scannable_opts[1].first.starts_with(to_scan)) {
					// Ambiguous long option
					nextArg();
					return ParsedOption{Sentinel::UnrecognizedOption, to_scan, received_prefix, this_prefix_type};
				}

				// Now we know exactly which option was specified, and we can parse its argument (if any) according to its ArgumentRequirement.
				ArgumentRequirement arg_req = scannable_opts[0].second->argRequirement;
				switch (arg_req) {
					case ArgumentRequirement::NoArgument:
						if (!current.substr(to_scan.size()).empty()) {
							// There is extra stuff after the long option, which is invalid.
							nextArg();
							return ParsedOption{Sentinel::UnrecognizedOption, current, received_prefix, this_prefix_type};
						}
						nextArg();
						return make_option_result(scannable_opts[0].second, to_scan);
					case ArgumentRequirement::RequiredArgument:
						if (current.size() > to_scan.size() && current[to_scan.size()] == config::long_argument_separator) {
							// The argument is the rest of the current string after the long argument separator (possibly empty)
							std::string_view arg = current.substr(to_scan.size() + 1);
							nextArg();
							return make_option_result(scannable_opts[0].second, to_scan, arg);
						} else {
							// The argument is the next argument, if there is one
							nextArg();
							if (current_index < max_index) {
								std::string_view arg = fetchCurrentArg();
								nextArg();
								return make_option_result(scannable_opts[0].second, to_scan, arg);
							} else {
								// No more arguments available
								return ParsedOption{Sentinel::MissingRequiredArgument, to_scan, received_prefix, this_prefix_type};
							}
						}
					case ArgumentRequirement::OptionalArgument:
						if (current.size() > to_scan.size() && current[to_scan.size()] == config::long_argument_separator) {
							// The argument is the rest of the current string after the long argument separator (possibly empty)
							std::string_view arg = current.substr(to_scan.size() + 1);
							nextArg();
							return make_option_result(scannable_opts[0].second, to_scan, arg);
						} else {
							// There is no argument, and it cannot be the next argument, so we just return the option with no argument.
							nextArg();
							return make_option_result(scannable_opts[0].second, to_scan, std::nullopt);
						}
				}
			} else {
				// Non-option argument
				nextArg();
				return ParsedOption{Sentinel::NonOptionArgument, {}, {}, PrefixType::NONE, full_input};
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
		std::string_view current_option_prefix;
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
			current_option_prefix = {};
			current_prefix_type = PrefixType::NONE;
		}
		void nextArg() {
			current_index++;
			current_short_option_index = 0;
			current_option_prefix = {};
			current_prefix_type = PrefixType::NONE;
		}

		static constexpr std::size_t N = []() consteval {
			std::size_t count = 0;
			((option_like<OptionsAndHelpText> ? count++ : 0), ...);
			return count;
		}();
		using OptionArray = std::array<OptionView, N>;

		static constexpr OptionArray options = []() consteval {
			OptionArray arr{};
			std::size_t index = 0;
			auto add_option = [&](const auto& opt) {
				if constexpr (option_like<std::remove_cvref_t<decltype(opt)>>) {
					arr[index++] = OptionView{
						opt.shortOption,
						opt.longOption.view(),
						opt.descriptionText.view(),
						opt.argRequirement,
						opt.argumentPlaceholder.view(),
						opt.isNegatable
					};
				}
			};
			(add_option(OptionsAndHelpText{}), ...);
			return arr;
		}();

		static_assert([]() constexpr {
			for (std::size_t i = 0; i < N; i++) {
				for (std::size_t j = i + 1; j < N; j++) {
					if (options[i].shortOption == options[j].shortOption) return false;
					if (!options[i].longOption.empty() && options[i].longOption == options[j].longOption) return false;
				}
			}
			return true;
		}(), "Duplicate option strings found in the provided options. Each option must have unique short and long option strings.");

		static_assert([]() constexpr {
			for (std::size_t i = 0; i < N; i++) {
				if (!options[i].longOption.empty() && options[i].longOption.find(config::long_argument_separator) != std::string_view::npos) return false;
			}
			return true;
		}(), "Long option strings cannot contain the long argument separator character. (Default is '=')");

		static constexpr std::string generateHelpString_stdstring() {
			/*
			Format:
			  -o, --output <arg>    Description wrapped
			                        at column 78 and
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
					std::size_t length = opt.generateHelpStringLabel(config::short_option_prefix.view(), config::long_option_prefix.view(), config::long_argument_separator).length();
					if (length > max_length) max_length = length;
				}
				return max_length;
			}();

			// If the labels themselves take up the entire line (78 columns),
			// then the descriptions should be printed on the lines following the labels,
			// indented with 4 spaces instead of 2
			bool print_descriptions_on_new_lines = longest_label_length + 2 + 1 >= 64;
			// +2 for the "  " before the label, +1 for at least one space before the description
			// and an arbitrary minimum "description line length."
			const std::size_t padding_target = print_descriptions_on_new_lines ? 4 : longest_label_length + 1;
			const std::size_t description_start_column = print_descriptions_on_new_lines ? 4 : padding_target + 2;

			auto print_option = [&](const OptionView& opt) {
				auto label = opt.generateHelpStringLabel(config::short_option_prefix.view(), config::long_option_prefix.view(), config::long_argument_separator);
				result += "  ";
				result += label;
				std::size_t column = label.length();
				if (print_descriptions_on_new_lines) {
					result += '\n';
					column = 0;
				}
				while (column++ < padding_target) result += ' ';
				auto description_lines = opt.formatDescriptionLines(description_start_column);
				if (!description_lines.empty()) result += description_lines[0];
				for (std::size_t i = 1; i < description_lines.size(); i++) {
					result += '\n';
					result += std::string(description_start_column, ' ');
					result += description_lines[i];
				}
				result += '\n';
			};

			auto print_helptext = [&](const HelpTextView& ht) {
				auto helptext_lines = ht.formatHelpTextLines();
				for (const auto& line : helptext_lines) {
					result += line;
					result += '\n';
				}
			};

			auto print_element = [&]<typename Element>(std::type_identity<Element>) {
				if constexpr (option_like<Element>) {
					print_option(OptionView{
						Element::shortOption,
						Element::longOption.view(),
						Element::descriptionText.view(),
						Element::argRequirement,
						Element::argumentPlaceholder.view(),
						Element::isNegatable
					});
				} else if constexpr (helptext_like<Element>) {
					print_helptext(HelpTextView{
						Element::help_text.view()
					});
				}
			};

			(print_element(std::type_identity<OptionsAndHelpText>{}), ...);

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

		struct AmbiguityResult {
			bool is_ambiguous = false;
			std::string_view witness_suffix;
			std::string_view witness_prefix;
		};

		static constexpr AmbiguityResult verify_no_ambiguity() {
			std::vector<std::pair<std::string_view, bool>> option_prefixes;
			for (const auto& [prefix, type] : prefixes) {
				if (is_short_prefix(type)) option_prefixes.push_back({prefix, true});
				else if (is_long_prefix(type)) option_prefixes.push_back({prefix, false});
			}

			auto validate_short_prefix_against_delta = [&](std::string_view delta) -> AmbiguityResult {
				std::string_view witness;
				for (std::size_t i = 0; i < delta.size(); ++i) {
					char c = delta[i];
					witness = delta.substr(0, i + 1);
					// Check: is this character in the delta a defined short option?
					auto it = std::lower_bound(short_opts.begin(), short_opts.end(), c, [](const auto& pair, char ch) { return pair.first < ch; });

					// If it's not a valid short option, there is no ambiguity.
					if (it == short_opts.end() || it->first != c) return {false, {}, {}};

					// If this short option can accept an argument, then the rest of the delta can be filled in by the argument,
					// which guarantees that this is ambiguous.
					if (it->second->argRequirement != ArgumentRequirement::NoArgument) return {true, witness, {}}; // Ambiguous grammar

					// If this is a valid short-option which does not accept an argument,
					// keep checking the rest of the delta.
				}
				// If we reach here, all characters in the delta are valid and clusterable short options
				// That means the grammar is ambiguous.
				return {true, witness, {}};
			};

			auto validate_long_prefix_against_delta = [&](std::string_view delta) -> AmbiguityResult {
				std::string_view delta_trim = delta.substr(0, delta.find(config::long_argument_separator));

				// Search for any long-option that starts with delta_trim. If any exist, then the grammar is ambiguous.
				// (This also holds for the case that delta_trim is the empty string:
				//  a token starting with `longer` (`shorter` + delta) matches both prefixes,
				//  and the parser cannot determine which matched -- regardless of whether
				//  the response to each match would be the same or different.)
				auto it = std::lower_bound(long_opts.begin(), long_opts.end(), delta_trim, [](const auto& pair, std::string_view sv) { return pair.first < sv; });
				bool ambiguous = (it != long_opts.end() && it->first.starts_with(delta_trim));
				if (ambiguous) return {true, delta_trim, {}};
				else return {false, {}, {}};

				// With long_argument_separator in delta this is conservative:
				// delta_trim may be an ambiguous abbreviation (safe), or match a no-arg option (also safe)
				// but this config is exotic enough that I think the conservatism is justified.
			};

			auto validate_against_delta = [&](std::string_view delta, bool is_short) -> AmbiguityResult {
				if (is_short) return validate_short_prefix_against_delta(delta);
				else return validate_long_prefix_against_delta(delta);
			};

			// No explicit skip for "", "-", or "--" is necessary:
			// a witness T that is special (one of the above 3) has a non-special extension via cluster/name continuation,
			// rejection in these cases is *exact*, not conservative.
			for (std::size_t i = 0; i < option_prefixes.size(); ++i) {
				const auto& [prefix_i, is_short_i] = option_prefixes[i];
				for (std::size_t j = i + 1; j < option_prefixes.size(); ++j) {
					const auto& [prefix_j, is_short_j] = option_prefixes[j];
					if (prefix_i.starts_with(prefix_j)) {
						std::string_view delta = prefix_i.substr(prefix_j.size());
						auto result = validate_against_delta(delta, is_short_j);
						if (result.is_ambiguous) return {true, result.witness_suffix, prefix_j};
					}

					// Prefixes are sorted by length-descending,
					// so there's no need to check if prefix_j.starts_with(prefix_i).
				}
			}

			return {false, {}, {}};
		}

	#if __cplusplus >= 202400L
		// With C++26, we can display exactly what the ambiguity is in the static_assert message, which is very helpful for debugging.
		static constexpr AmbiguityResult ambiguity_result = verify_no_ambiguity();
		static_assert(!ambiguity_result.is_ambiguous,
			std::string("Ambiguous configuration detected. Input string \"")
			+ std::string(ambiguity_result.witness_prefix) + std::string(ambiguity_result.witness_suffix)
			+ "\" can be parsed in multiple ways.");
	#else
		// Otherwise, sadly, we'll *have* be satisfied with just saying that there *is* an ambiguity.
		static_assert(!verify_no_ambiguity().is_ambiguous, "Ambiguous configuration detected. Some inputs can be parsed in multiple ways.");
	#endif
};

} // namespace GXGetOpt

#endif // GXGETOPT_H_
