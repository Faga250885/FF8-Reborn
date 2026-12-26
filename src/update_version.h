#pragma once
// Build numbers increase independently on each release channel.
namespace update_version {
#ifdef GEO_STEAM_DECK
constexpr char channel[]="deck", tag[]="v1.7.0-deck.1";
constexpr unsigned build=1070001;
#else
constexpr char channel[]="windows", tag[]="v1.7.0";
constexpr unsigned build=1070000;
#endif
}
