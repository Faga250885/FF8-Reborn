#pragma once
// Build numbers increase independently on each release channel.
namespace update_version {
#ifdef GEO_STEAM_DECK
constexpr char channel[]="deck", tag[]="v1.7.7-deck.1";
constexpr unsigned build=1070701;
#else
constexpr char channel[]="windows", tag[]="v1.7.7";
constexpr unsigned build=1070700;
#endif
}
