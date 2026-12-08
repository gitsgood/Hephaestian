/**
 * @file StableEntityIdentifier.h
 * @brief An entity's permanent identity: the same in every run, in saved scenes, and on every machine.
 */
#ifndef HEPHAESTIAN_STABLEENTITYIDENTIFIER_H
#define HEPHAESTIAN_STABLEENTITYIDENTIFIER_H

#include <charconv>
#include <compare>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace Hephaestian
{

/**
 * @brief An entity's permanent identity, unlike entt::entity (an index into the registry that depends on creation
 * order and gets recycled).
 *
 * 64 random bits, chosen once by Scene::createEntity and saved in the scene file ("uid"), so it survives saving,
 * loading, and being sent to another machine. Its own type, so it can't be mixed up with an entt::entity, a tick number
 * or an asset identifier.
 */
struct StableEntityIdentifier
{
	std::uint64_t m_Value{ 0 };	///< 0 = no identifier

	/**
	 * @brief Whether this names an entity at all.
	 * @return False for the default (0).
	 */
	[[nodiscard]] constexpr bool isValid() const noexcept { return m_Value != 0; }

	/** @brief Compares the values (== and != come with it). */
	[[nodiscard]] constexpr auto operator<=>(const StableEntityIdentifier&) const noexcept = default;
};

/**
 * @brief How a stable identifier is written in a scene file: 16 hex digits.
 *
 * A string rather than a JSON number: numbers above 2^53 lose precision in JavaScript and many JSON tools.
 * @param Identifier The identifier.
 * @return Like "9f3a61c0d2b84e17".
 */
[[nodiscard]] inline std::string formatStableEntityIdentifier(StableEntityIdentifier Identifier)
{
	return std::format("{:016x}", Identifier.m_Value);
}

/**
 * @brief Reads a stable identifier written by formatStableEntityIdentifier.
 * @param IdentifierText Hex digits (1 to 16 of them).
 * @return The identifier, or std::nullopt if the text isn't hex, has anything after the digits, or is 0.
 */
[[nodiscard]] inline std::optional<StableEntityIdentifier> parseStableEntityIdentifier(std::string_view IdentifierText)
{
	std::uint64_t ParsedValue{ 0 };
	const char* const TextEnd = IdentifierText.data() + IdentifierText.size();
	const auto [ParseEnd, ParseError] = std::from_chars(IdentifierText.data(), TextEnd, ParsedValue, 16);
	if (ParseError != std::errc{} || ParseEnd != TextEnd || ParsedValue == 0)
	{
		return std::nullopt;
	}
	return StableEntityIdentifier{ ParsedValue };
}

}

#endif // !HEPHAESTIAN_STABLEENTITYIDENTIFIER_H