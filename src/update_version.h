#pragma once
// Build numbers increase independently on each release channel.
namespace update_version {
#ifdef GEO_STEAM_DECK
constexpr char channel[]="deck", tag[]="v1.7.2-deck.4";
constexpr unsigned build=1070204;
#else
constexpr char channel[]="windows", tag[]="v1.7.2";
constexpr unsigned build=1070200;
#endif
}
