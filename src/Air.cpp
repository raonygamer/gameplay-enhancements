#include <gameplay/Air.hpp>

#include <cmath>

namespace gameplay
{
    namespace
    {
        constexpr double ReferencePressure = 101.325;     ///< ISO 9613-1's reference pressure in kilopascals.
        constexpr double ReferenceTemperature = 293.15;   ///< ISO 9613-1's reference temperature in kelvins.
        constexpr double TriplePointTemperature = 273.16; ///< Water's triple point in kelvins.
        constexpr double CelsiusZero = 273.15;            ///< 0 °C in kelvins.
        constexpr double NeperToDecibel = 8.686;          ///< 20 log10(e), as ISO 9613-1 rounds it.
    }

    double Air::GetAbsorption(double frequency) const noexcept
    {
        // ISO 9613-1, equations (3) to (5) and annex B for the molar concentration of water vapour.
        const double pressure = Pressure / ReferencePressure;
        const double temperature = (Temperature + CelsiusZero) / ReferenceTemperature;
        const double kelvins = Temperature + CelsiusZero;
        const double saturation = std::pow(10.0, -6.8346 * std::pow(TriplePointTemperature / kelvins, 1.261) + 4.6151);
        const double water = RelativeHumidity * saturation / pressure;
        const double oxygen = pressure * (24.0 + 4.04e4 * water * (0.02 + water) / (0.391 + water));
        const double nitrogen = pressure / std::sqrt(temperature) * (9.0 + 280.0 * water * std::exp(-4.170 * (std::cbrt(1.0 / temperature) - 1.0)));
        const double squared = frequency * frequency;
        const double classical = 1.84e-11 / pressure * std::sqrt(temperature);
        const double relaxation = std::pow(temperature, -2.5) * (0.01275 * std::exp(-2239.1 / kelvins) / (oxygen + squared / oxygen) +
                                                                 0.1068 * std::exp(-3352.0 / kelvins) / (nitrogen + squared / nitrogen));
        return NeperToDecibel * squared * (classical + relaxation);
    }
}
