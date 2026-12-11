// SPDX-License-Identifier: MIT

// The profiles of games (see profiles.h). ntdlib's game_setups.h contains the SHA-1s of the games' main.dol files and
// the tables of what the games set up for their sounds, with the addresses in the games' code. The profiles below set
// up the performance of a sound from those tables. Some set-ups use no table of ntdlib: the steps of City Folk's
// gyroids, and the lost sends on bus B of the Mii Channel and the Wii Shop Channel.

#include "profiles.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ntdlib/rvl/snd/game_effects.h"
#include "ntdlib/rvl/snd/game_setups.h"
#include "ntdlib/sequence_export/performance.h"
#include "xsflib/sha1.h"

namespace revosf2
{

namespace
{

namespace snd = ntdlib::rvl::snd;
using ntdlib::sequence_export::PerformOptions;

static_assert(snd::kCityFolkMuseumTracks.size() == kMuseumArrangements, "--museum names each of the arrangements");

// A game's main.dol, by its SHA-1, and the game's profile.
struct ProfileDol
{
    std::string_view sha1;
    Profile profile;
};

// The profile of each game's main.dol.
constexpr std::array<ProfileDol, 15> kProfileDols = {{
    {snd::kCityFolkSha1, Profile::kCityFolk},
    {snd::kCityFolkEuropeSha1, Profile::kCityFolk},
    {snd::kWiiPlaySha1, Profile::kWiiPlay},
    {snd::kWiiPlayEuropeSha1, Profile::kWiiPlay},
    {snd::kWiiMusicSha1, Profile::kWiiMusic},
    {snd::kWiiMusicEuropeSha1, Profile::kWiiMusic},
    {snd::kMiiChannelSha1, Profile::kMiiChannel},
    {snd::kWiiShopChannelSha1, Profile::kWiiShopChannel},
    {snd::kWiiSportsSha1, Profile::kWiiSports},
    {snd::kWiiSportsEuropeSha1, Profile::kWiiSports},
    {snd::kMarioKartSha1, Profile::kMarioKart},
    {snd::kMarioKartEuropeSha1, Profile::kMarioKart},
    {snd::kSmoothMovesSha1, Profile::kSmoothMoves},
    {snd::kSmoothMovesEuropeSha1, Profile::kSmoothMoves},
    {snd::kSmoothMovesJapanSha1, Profile::kSmoothMoves},
}};

// A send of -1 from a sound to a bus brings the sum of the sound send and each track send down to 0 or below. Every
// CC91 for bus A, or CC93 for bus B, is then 0. The send stands in for a bus without an effect: AX mixes a bus into the
// output only once an effect's callback is set on it.
constexpr float kNoSend = -1.0f;

// The start tracks that `starts` lists for the sound named `sound`. Nothing if `starts` doesn't name it.
std::optional<uint16_t> StartTracksOf(std::span<const snd::StartTracks> starts, std::string_view sound)
{
    const auto start = std::ranges::find(starts, sound, &snd::StartTracks::sound);
    return start == starts.end() ? std::nullopt : std::optional<uint16_t>(start->tracks);
}

// Sets each variable that `values` names for the sound named `sound` to its value, unless --var sets it.
void SetStartVariables(std::span<const snd::StartVariable> values, std::string_view sound, PerformOptions& perform)
{
    for (const snd::StartVariable& value : values)
    {
        if (value.sound == sound)
        {
            perform.variables.try_emplace(value.variable, value.value);
        }
    }
}

// The variants of a game's table `variants`. A variant's files add "_" and the words of its state to the sound's label,
// with "_" in place of each space. A variant has no tempo. A state that plays at another tempo gets no conversion.
std::vector<Variant> VariantsIn(std::span<const snd::TrackVariant> variants)
{
    std::vector<Variant> found;
    for (const snd::TrackVariant& variant : variants)
    {
        if (variant.tempo_ratio != 1.0f)
        {
            continue;
        }

        std::string suffix = "_" + std::string(variant.state);
        std::ranges::replace(suffix, ' ', '_');
        found.push_back({variant.sound, std::move(suffix), variant.tracks});
    }

    return found;
}

// The gyroids' sounds (SEQ_HNW_*) play in step with the music. The game counts the music's steps in its global variable
// 2, a sequence's variable 18. The start of the music sets the count to 0 (0x801d4510, from 0x801cbc74). 0x801d4384
// reads the music's tick and adds 1 to the count each time the tick passes a step. After 15, the count goes back to 0
// (0x801d445c to 0x801d4494). A gyroid's sequence copies the variable as it starts. The sequence plays a step each time
// the variable changes. The profile plays one step: one frame after the start, the variable changes to the count's next
// value. Without --var, the Wii's global variables start at 0.
constexpr uint8_t kStepVariable = 18;
constexpr int16_t kLastStep = 15;

// Smooth Moves' bus A keeps the reverb of the last piece of music that gave its variable 0 a value. A conversion plays
// each piece of a microgame with the bus as the stage that plays it first in the story leaves it
// (snd::SmoothMovesStartValue): the preset of its row, or a bus without the reverb, whose sends leave CC91. The music
// between the microgames picks a row, or clears the bus, as it starts. The conversion of a piece of music follows its
// variables (the preset rule of ntdlib's Cc91EffectOf).
void SetUpSmoothMovesSound(std::string_view sound, PerformOptions& perform)
{
    std::optional<ntdlib::sequence_export::Cc91Effect>& effect = perform.cc91_effects[0];
    if (!effect)
    {
        return;
    }

    if (const std::optional<int16_t> start = snd::SmoothMovesStartValue(sound))
    {
        effect->start_preset = *start;
    }
}

// City Folk's profile plays each hourly piece and each piece of town music with the tracks of the weather that
// --weather selects (snd::kCityFolkPieces), and the museum's music in the arrangement that --museum selects
// (snd::kCityFolkMuseumTracks). Without --weather and --museum, each piece converts once more in each arrangement that
// the game doesn't start it in (snd::kCityFolkVariants). The music sends to bus A are those that the game sets as it
// starts the music (snd::kCityFolkMusicSend and kCityFolkSongSend).
void SetUpCityFolkSound(const Arrangements& arrangements, std::string_view sound, PerformOptions& perform)
{
    if (sound.starts_with("SEQ_HNW_"))
    {
        const auto given = perform.variables.find(kStepVariable);
        const int step = given == perform.variables.end() ? 0 : given->second;
        const int16_t next = step < kLastStep ? static_cast<int16_t>(step + 1) : int16_t{0};
        perform.changes.push_back({.frame = 1, .index = kStepVariable, .value = next});
        return;
    }

    if (sound.starts_with(snd::kCityFolkSongPrefix))
    {
        perform.fx_sends[0] = snd::kCityFolkSongSend;
        return;
    }

    if (sound == snd::kCityFolkMuseum)
    {
        perform.tracks = snd::kCityFolkMuseumTracks[static_cast<std::size_t>(arrangements.museum - 1)];
        return;
    }

    const auto piece = std::ranges::find(snd::kCityFolkPieces, sound, &snd::WeatherTracks::sound);
    if (piece != snd::kCityFolkPieces.end())
    {
        perform.tracks = snd::CityFolkTracks(*piece, static_cast<std::size_t>(arrangements.weather));
        perform.fx_sends[0] = snd::kCityFolkMusicSend;
    }
}

// Six of Wii Play's minigames change the tracks of their music as a game goes on. A piece's conversion plays the tracks
// that sound as the music starts (snd::kWiiPlayStarts). Its variants play each later set of tracks
// (snd::kWiiPlayVariants). The variants _rally play the rally's arrangement of Table Tennis. During one player's rally,
// 0x80235540 also sets a tempo ratio of 0.96 to 1.14 by the rally's level. The conversions play a ratio of 1. Billiards
// halves the sound's volume in its states 2 and 3. The variants play at the sound's full volume. The addresses are
// those of the USA release. The European release has the same code, 0x110 bytes later: 0x80235650 there.
void SetUpWiiPlaySound(std::string_view sound, PerformOptions& perform)
{
    perform.tracks = StartTracksOf(snd::kWiiPlayStarts, sound).value_or(perform.tracks);
}

// Wii Music's main menu plays RP_MUSIC_MAINMENU_BACKTRACK of MusicStatic's rp_Music_sound.brsar with some of its
// tracks. Pitch Perfect plays its beats with some of theirs (snd::kWiiMusicStarts). Each sound's conversion plays the
// tracks that the game starts it with. Its variants play the others (snd::kWiiMusicVariants).
//
// Pitch Perfect's phrases and the jingles of its pictures send to bus A (snd::IsPitchPerfectSendSound and
// kPitchPerfectSend). In a jam session, the instrument engine sets sends on the instruments that a player plays
// (0x8036a8ec, 0x80373ce4 and 0x8041457c). The stage picks them. The archive doesn't name the stage. The conversions
// leave these sends out.
void SetUpWiiMusicSound(std::string_view sound, PerformOptions& perform)
{
    if (const std::optional<uint16_t> tracks = StartTracksOf(snd::kWiiMusicStarts, sound))
    {
        perform.tracks = *tracks;
    }
    else if (snd::IsPitchPerfectSendSound(sound))
    {
        perform.fx_sends[0] = snd::kPitchPerfectSend;
    }
}

// The Mii Channel's music, SEQ_TMP_BGM, converts with every track but 10 and 11 (snd::kMiiChannelStarts). Each variant
// plays the tracks of another state (snd::kMiiChannelVariants). The plaza's speed-up plays the tracks of boot at
// another tempo. It gets no conversion (VariantsIn). The channel also turns its music down to 0.4. The conversions play
// the music at its full volume.
//
// The channel's starters of sound effects send to bus A (snd::kMiiChannelEffectSend). The channel's reverb is there.
// AxManager::AppendEffect (0x800f1e40) has one caller, 0x80151074, and it puts the reverb on bus A. Nothing puts an
// effect on bus B. The sequences' sends to bus B are lost (kNoSend).
void SetUpMiiChannelSound(std::string_view sound, PerformOptions& perform)
{
    if (const std::optional<uint16_t> tracks = StartTracksOf(snd::kMiiChannelStarts, sound))
    {
        perform.tracks = *tracks;
    }
    else
    {
        perform.fx_sends[0] = snd::kMiiChannelEffectSend;
    }

    perform.fx_sends[1] = kNoSend;
}

// The Wii Shop Channel starts every sound without a StartInfo, and sets no send, no track and no variable. Its sound
// start-up (0x80023aa0) puts FxReverbHi on bus A (0x80023b80). Nothing puts an effect on bus B. The sequences' sends to
// bus B are lost.
void SetUpWiiShopChannelSound(PerformOptions& perform)
{
    perform.fx_sends[1] = kNoSend;
}

// Golf's wind plays at a speed of 8 and in direction 0 (snd::kWiiSportsWind). --var sets another speed or direction.
void SetUpWiiSportsSound(std::string_view sound, PerformOptions& perform)
{
    SetStartVariables(snd::kWiiSportsWind, sound, perform);
}

// Mario Kart Wii changes the tracks of two pieces of the music in its menus with the menus (snd::kMarioKartStarts).
// Each piece's conversion plays state 0. Its variants play the others (snd::kMarioKartVariants). In SEQ_O_SELECT's
// states 1 and 2, track 0 plays at 0.93 of its volume. A conversion can't express that level, and plays it 0.63 dB
// louder. Six sound effects start with variable 0 at the value of their first play (snd::kMarioKartValues). --var sets
// another value.
void SetUpMarioKartSound(std::string_view sound, PerformOptions& perform)
{
    perform.tracks = StartTracksOf(snd::kMarioKartStarts, sound).value_or(perform.tracks);
    SetStartVariables(snd::kMarioKartValues, sound, perform);
}

} // namespace

std::optional<Weather> WeatherNamed(std::string_view name)
{
    constexpr std::array<std::pair<std::string_view, Weather>, 3> kNames = {
        {{"fine", Weather::kFine}, {"rain", Weather::kRain}, {"snow", Weather::kSnow}}};
    for (const auto& [weather_name, weather] : kNames)
    {
        if (name == weather_name)
        {
            return weather;
        }
    }

    return std::nullopt;
}

Profile ProfileOf(std::span<const uint8_t> dol)
{
    const std::string sha1 = xsflib::Sha1::Hex(xsflib::Sha1::Of(dol));
    const auto found = std::ranges::find(kProfileDols, std::string_view(sha1), &ProfileDol::sha1);

    return found == kProfileDols.end() ? Profile::kNone : found->profile;
}

std::vector<Variant> VariantsOf(Profile profile, bool chosen)
{
    if (profile == Profile::kCityFolk)
    {
        return chosen ? std::vector<Variant>() : VariantsIn(snd::kCityFolkVariants);
    }

    if (profile == Profile::kWiiPlay)
    {
        return VariantsIn(snd::kWiiPlayVariants);
    }

    if (profile == Profile::kWiiMusic)
    {
        return VariantsIn(snd::kWiiMusicVariants);
    }

    if (profile == Profile::kMiiChannel)
    {
        return VariantsIn(snd::kMiiChannelVariants);
    }

    return profile == Profile::kMarioKart ? VariantsIn(snd::kMarioKartVariants) : std::vector<Variant>();
}

std::vector<Variant> VariantsOfSound(Profile profile, bool chosen, std::string_view sound)
{
    std::vector<Variant> found = VariantsOf(profile, chosen);
    std::erase_if(found, [sound](const Variant& variant) { return variant.sound != sound; });

    return found;
}

void SetUpSound(Profile profile, const Arrangements& arrangements, std::string_view sound, PerformOptions& perform)
{
    if (profile == Profile::kCityFolk)
    {
        SetUpCityFolkSound(arrangements, sound, perform);
    }
    else if (profile == Profile::kWiiPlay)
    {
        SetUpWiiPlaySound(sound, perform);
    }
    else if (profile == Profile::kWiiMusic)
    {
        SetUpWiiMusicSound(sound, perform);
    }
    else if (profile == Profile::kMiiChannel)
    {
        SetUpMiiChannelSound(sound, perform);
    }
    else if (profile == Profile::kWiiShopChannel)
    {
        SetUpWiiShopChannelSound(perform);
    }
    else if (profile == Profile::kWiiSports)
    {
        SetUpWiiSportsSound(sound, perform);
    }
    else if (profile == Profile::kMarioKart)
    {
        SetUpMarioKartSound(sound, perform);
    }
    else if (profile == Profile::kSmoothMoves)
    {
        SetUpSmoothMovesSound(sound, perform);
    }
}

} // namespace revosf2
