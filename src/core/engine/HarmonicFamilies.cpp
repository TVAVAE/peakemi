#include <peakemi/core/HarmonicFamilies.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>

namespace peakemi {
namespace {

/// Harmonic numbers tried for a single peak taken as the n-th of a fundamental.
constexpr int MaximumDivisor = 16;
/// Harmonic numbers tried for the spacing of two peaks.
constexpr int MaximumSpacingDivisor = 3;
/// Beyond this, a "harmonic" is too far up for a fundamental this low to mean much.
constexpr double MaximumHarmonic = 1000.0;

struct Candidate
{
    double fundamental{0.0};
    std::vector<HarmonicMember> members;
    int expected{0};
    double score{0.0};
};

/// The peaks that are harmonics of @p fundamental, one per harmonic number
/// (the nearest), within @p tolerance hertz.
[[nodiscard]] std::vector<HarmonicMember>
membersOf(double fundamental, const std::vector<EmissionPeak>& peaks, double tolerance)
{
    std::map<int, std::pair<double, EmissionPeak>> nearest;
    for (const auto& peak : peaks) {
        const auto frequency = static_cast<double>(peak.frequency.value());
        const double ratio = frequency / fundamental;
        if (ratio > MaximumHarmonic + 0.5) {
            continue;
        }
        const int n = static_cast<int>(std::lround(ratio));
        if (n < 1) {
            continue;
        }
        const double distance = std::abs(frequency - n * fundamental);
        if (distance > tolerance) {
            continue;
        }
        const auto found = nearest.find(n);
        if (found == nearest.end() || distance < found->second.first) {
            nearest[n] = {distance, peak};
        }
    }
    std::vector<HarmonicMember> members;
    members.reserve(nearest.size());
    for (const auto& [n, entry] : nearest) {
        members.push_back(HarmonicMember{.harmonic = n, .peak = entry.second});
    }
    return members;
}

/// The fundamental that fits @p members best, by least squares on f = n F.
[[nodiscard]] double fitted(const std::vector<HarmonicMember>& members)
{
    double sumNf = 0.0;
    double sumNn = 0.0;
    for (const auto& member : members) {
        const auto n = static_cast<double>(member.harmonic);
        sumNf += n * static_cast<double>(member.peak.frequency.value());
        sumNn += n * n;
    }
    return sumNn > 0.0 ? sumNf / sumNn : 0.0;
}

[[nodiscard]] std::optional<Candidate>
evaluate(double guess, const std::vector<EmissionPeak>& peaks, const HarmonicSearch& search)
{
    const auto tolerance = static_cast<double>(search.tolerance.value());
    const auto minimum = static_cast<double>(search.minimumFundamental.value());
    if (guess < minimum) {
        return std::nullopt;
    }
    // Generous first, as a guess from one peak is off by that peak's error
    // divided by n; then fitted to what it caught and taken again strictly.
    auto members = membersOf(guess, peaks, 2.0 * tolerance);
    if (static_cast<int>(members.size()) < search.minimumMembers) {
        return std::nullopt;
    }
    const double fundamental = fitted(members);
    if (fundamental < minimum) {
        return std::nullopt;
    }
    members = membersOf(fundamental, peaks, tolerance);
    if (static_cast<int>(members.size()) < search.minimumMembers) {
        return std::nullopt;
    }
    const int expected = members.back().harmonic - members.front().harmonic + 1;
    const double share = static_cast<double>(members.size()) / expected;
    if (share < search.minimumShare) {
        return std::nullopt;
    }
    Candidate candidate;
    candidate.fundamental = fitted(members);
    candidate.members = std::move(members);
    candidate.expected = expected;
    // Many members, few gaps -- the members counting for more: twice the
    // fundamental explains the even harmonics with fewer gaps but leaves the
    // odd ones out, and its subharmonics catch the same peaks but leave twice,
    // three times as many harmonics empty.
    candidate.score = static_cast<double>(candidate.members.size()) * std::sqrt(share);
    return candidate;
}

} // namespace

int HarmonicFamily::failingOrMarginal() const
{
    return static_cast<int>(std::count_if(members.begin(), members.end(), [](const auto& member) {
        return member.peak.verdict == Verdict::Fail || member.peak.verdict == Verdict::Marginal;
    }));
}

std::vector<HarmonicFamily> findHarmonicFamilies(std::vector<EmissionPeak> peaks,
                                                 const HarmonicSearch& search)
{
    std::sort(peaks.begin(), peaks.end(), [](const auto& a, const auto& b) {
        return a.frequency < b.frequency;
    });

    std::vector<HarmonicFamily> families;
    while (static_cast<int>(families.size()) < search.maximumFamilies &&
           static_cast<int>(peaks.size()) >= search.minimumMembers)
    {
        // Every fundamental worth trying: a peak as its n-th harmonic, or the
        // spacing of two peaks as one, two or three times it.
        std::vector<double> guesses;
        guesses.reserve(peaks.size() * MaximumDivisor +
                        peaks.size() * peaks.size() * MaximumSpacingDivisor / 2);
        for (std::size_t i = 0; i < peaks.size(); ++i) {
            const auto frequency = static_cast<double>(peaks[i].frequency.value());
            for (int n = 1; n <= MaximumDivisor; ++n) {
                guesses.push_back(frequency / n);
            }
            for (std::size_t j = i + 1; j < peaks.size(); ++j) {
                const auto spacing = static_cast<double>(peaks[j].frequency.value()) - frequency;
                for (int k = 1; k <= MaximumSpacingDivisor; ++k) {
                    guesses.push_back(spacing / k);
                }
            }
        }

        std::optional<Candidate> best;
        for (const double guess : guesses) {
            auto candidate = evaluate(guess, peaks, search);
            if (!candidate) {
                continue;
            }
            const bool better =
                !best || candidate->score > best->score + 1e-9 ||
                // Equal: the higher fundamental, the one with fewer harmonics to explain.
                (std::abs(candidate->score - best->score) <= 1e-9 &&
                 candidate->fundamental > best->fundamental);
            if (better) {
                best = std::move(candidate);
            }
        }
        if (!best) {
            break;
        }

        HarmonicFamily family;
        family.fundamental = Hertz{static_cast<std::int64_t>(std::llround(best->fundamental))};
        family.members = best->members;
        family.expected = best->expected;
        // Each peak in one family: the next search is over what is left.
        std::erase_if(peaks, [&](const EmissionPeak& peak) {
            return std::any_of(family.members.begin(), family.members.end(), [&](const auto& m) {
                return m.peak.frequency == peak.frequency;
            });
        });
        families.push_back(std::move(family));
    }
    return families;
}

} // namespace peakemi
