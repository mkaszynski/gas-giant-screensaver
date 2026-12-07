#include "weather.hpp"
#include "weather_dispatch.hpp"
#include <iostream>
#include <stdexcept>
using namespace observatory;
void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}
void testNoiseGradients(const std::vector<uint8_t> &noise) {
  const auto bound = weatherNoiseGradients(noise);
  const std::array<double, 3> shapeBound{bound.shape.x, bound.shape.y,
                                         bound.shape.z};
  const std::array<double, 3> regionBound{bound.regional.x, bound.regional.y,
                                          bound.regional.z};
  for (auto value : shapeBound)
    require(value >= 0. && double(float(value)) == value,
            "primary bounds upload exactly as float");
  for (auto value : regionBound)
    require(value > 0. && double(float(value)) == value,
            "regional bounds upload exactly as float");
  bool rejected = false;
  try {
    weatherNoiseGradients(std::vector<uint8_t>{0});
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  require(rejected, "gradient source size must be validated");
  constexpr int n = weatherNoiseSize;
  std::vector<uint8_t> ramp(n * n * n * 4);
  for (int z = 0; z < n; ++z)
    for (int y = 0; y < n; ++y)
      for (int x = 0; x < n; ++x)
        ramp[((z * n + y) * n + x) * 4] = uint8_t(x * 4);
  const auto wrapped = weatherNoiseGradients(ramp);
  require(wrapped.shape.x >= .55 * 252. * n / 255. && wrapped.shape.y == 0. &&
              wrapped.shape.z == 0.,
          "primary bound includes the larger periodic wrap edge");
  require(wrapped.regional.x >= 252. * n / 255.,
          "regional bound includes periodic wrap edges");
  std::vector<double> primary(n * n * n), regional((n / 2) * (n / 2) * (n / 2));
  for (size_t index = 0; index < primary.size(); ++index)
    primary[index] = (.55 * noise[index * 4] + .27 * noise[index * 4 + 1] +
                      .12 * noise[index * 4 + 2] + .06 * noise[index * 4 + 3]) /
                     255.;
  for (int z = 0; z < n / 2; ++z)
    for (int y = 0; y < n / 2; ++y)
      for (int x = 0; x < n / 2; ++x) {
        int sum = 0;
        for (int dz = 0; dz < 2; ++dz)
          for (int dy = 0; dy < 2; ++dy)
            for (int dx = 0; dx < 2; ++dx)
              sum +=
                  noise[(((z * 2 + dz) * n + y * 2 + dy) * n + x * 2 + dx) * 4];
        regional[(z * (n / 2) + y) * (n / 2) + x] = std::round(sum / 8.) / 255.;
      }
  const auto sample = [](const std::vector<double> &field, int size,
                         Vec3 point) {
    const std::array<double, 3> q{point.x * size - .5, point.y * size - .5,
                                  point.z * size - .5};
    std::array<int, 3> base{};
    std::array<double, 3> fraction{};
    for (int axis = 0; axis < 3; ++axis) {
      base[axis] = int(std::floor(q[axis]));
      fraction[axis] = q[axis] - base[axis];
    }
    const auto wrap = [size](int value) {
      return (value % size + size) % size;
    };
    double result = 0.;
    for (int z = 0; z < 2; ++z)
      for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 2; ++x)
          result +=
              field[(wrap(base[2] + z) * size + wrap(base[1] + y)) * size +
                    wrap(base[0] + x)] *
              (x ? fraction[0] : 1. - fraction[0]) *
              (y ? fraction[1] : 1. - fraction[1]) *
              (z ? fraction[2] : 1. - fraction[2]);
    return result;
  };
  for (int index = 0; index < 2000; ++index) {
    const auto random = [index](int axis) {
      return weather_detail::unit(weather_detail::hash(index, axis, 41));
    };
    Vec3 point{random(0) * 2. - .5, random(1) * 2. - .5, random(2) * 2. - .5};
    Vec3 delta{random(3) * .06 - .03, random(4) * .06 - .03,
               random(5) * .06 - .03};
    const Vec3 distance{std::abs(delta.x), std::abs(delta.y),
                        std::abs(delta.z)};
    require(std::abs(sample(primary, n, point + delta) -
                     sample(primary, n, point)) <=
                dot(bound.shape, distance) + 1.e-12,
            "primary bounds enclose continuous periodic interpolation");
    require(std::abs(sample(regional, n / 2, point + delta) -
                     sample(regional, n / 2, point)) <=
                dot(bound.regional, distance) + 1.e-12,
            "regional bounds enclose quantized mip interpolation");
  }
}
int main() {
  try {
    WeatherState calm;
    require(calm.calm(), "exactly zero storm and flash enable specialization");
    calm.storm = 1.e-30;
    require(!calm.calm(), "even a tiny growing storm retains the full model");
    calm.storm = 0.;
    calm.flashRadiance = 1.e-30;
    require(!calm.calm(), "subframe lightning cannot use the calm model");
    calm.flashRadiance = 0.;
    calm.cover = .9;
    calm.rain = .2;
    require(calm.calm(),
            "cloud cover and stratus rain remain dynamic in calm weather");
    for (auto size : {std::array<int, 2>{1920, 1080}, {641, 359}, {31, 1}}) {
      const int w = size[0], h = size[1];
      require(clearWeatherFirstRow(w, h, {0, .3, .95}, {1, 0, 0}, {0, .95, -.3},
                                   1., 2.) == h,
              "observer below clouds retains every complete column");
      require(clearWeatherFirstRow(w, h, {0, .3, .95}, {1, 0, 0}, {0, .95, -.3},
                                   2.001, 2.) == h,
              "cloud boundary has a float-safe altitude margin");
      for (double roll : {0., .25, -.25}) {
        Vec3 forward{0, .3, .95}, right{1, roll, 0}, up{0, .95, -.3};
        const int first =
            clearWeatherFirstRow(w, h, forward, right, up, 3., 2.);
        require(first >= 0 && first <= h && (first == h || first % 4 == 0),
                "dispatch cuts only at whole workgroups without gaps");
        for (int y = first; y < h; ++y)
          for (int x : {0, w - 1}) {
            const double qx =
                ((x + .5) / w * 2 - 1) * w / h * std::tan(29 * pi / 180);
            const double qy = ((y + .5) / h * 2 - 1) * std::tan(29 * pi / 180);
            require(forward.y + right.y * qx + up.y * qy > .001,
                    "every specialized ray points safely above the horizon");
          }
      }
    }
    require(clearWeatherFirstRow(1920, 1080, {0, 1, 0}, {1, 0, 0}, {0, 0, 1},
                                 3., 2.) == 1080,
            "unsupported camera orientation retains full shader");
    require(clearWeatherEndRow(1920, 1080, {0, 0, 1}, {1, 0, 0}, {0, 1, 0},
                               .7128, 1.0817) > 400,
            "below-base coastal ground exercises the smaller exact solver");
    for (double base : {.5, .999, 1., 1.001})
      require(clearWeatherEndRow(1920, 1080, {0, 0, 1}, {1, 0, 0}, {0, 1, 0},
                                 1., base) == 0,
              "inside/above clouds and unsafe boundary keep complete columns");
    require(clearWeatherEndRow(1920, 1080, {0, 0, 1}, {1, 0, 0}, {0, 0, 1}, 1.,
                               2.) == 0,
            "unsupported downward-row camera keeps complete columns");
    for (auto size : {std::array<int, 2>{1920, 1080}, {641, 359}, {31, 1}})
      for (double pitch : {-.5, 0., .5})
        for (double roll : {-.25, 0., .25})
          for (double altitude : {0., .7128, 1., 10.})
            for (double gap : {.0021, .1, .5, 5.}) {
              const int w = size[0], h = size[1];
              const Vec3 forward{0, pitch, 1}, right{1, roll, .1},
                  up{0, 1, -pitch};
              const int end = clearWeatherEndRow(w, h, forward, right, up,
                                                 altitude, altitude + gap);
              require(end >= 0 && end <= h && (end == h || end % 4 == 0),
                      "lower dispatch cuts only at complete workgroups");
              for (int y = 0; y < end; ++y)
                for (int x : {0, w / 2, w - 1}) {
                  const double qx = ((x + .5) / w * 2 - 1) * w / h *
                                    std::tan(29 * pi / 180),
                               qy = ((y + .5) / h * 2 - 1) *
                                    std::tan(29 * pi / 180);
                  const auto d = normalized(forward + right * qx + up * qy);
                  // Same stable inner-sphere root as the shader, evaluated in
                  // float to exercise its actual precision at grazing angles.
                  const float r = 6371.f, observer = float(altitude),
                              base = float(altitude + gap),
                              b = (r + observer) * float(d.y),
                              c = (observer - base) * (2 * r + observer + base),
                              root = std::sqrt(b * b - c),
                              stable = -b - (b >= 0 ? root : -root),
                              other = c / stable;
                  require(std::max(stable, other) > 100.f,
                          "every specialized ray exits the inner sphere after "
                          "the full 100 km weather interval");
                }
            }
    TravelLocation location{.37, .81};
    WeatherClimate wet{.9, 26, .1, .2}, dry{.1, 26, .1, 0},
        cold{.8, -12, .4, .1};
    for (auto climate : {wet, dry, cold}) {
      auto normal = weatherAt(climate, location, 1512.8);
      auto automatic =
          weatherAt(climate, location, 1512.8, 1. / 30, WeatherPreset::Auto);
      require(normal.cover == automatic.cover &&
                  normal.storm == automatic.storm &&
                  normal.flashRadiance == automatic.flashRadiance,
              "Auto preserves natural weather");
      auto clear =
          weatherAt(climate, location, 1512.8, 1. / 30, WeatherPreset::Clear);
      auto fair =
          weatherAt(climate, location, 1512.8, 1. / 30, WeatherPreset::Fair);
      auto overcast = weatherAt(climate, location, 1512.8, 1. / 30,
                                WeatherPreset::Overcast);
      auto fog =
          weatherAt(climate, location, 1512.8, 1. / 30, WeatherPreset::Fog);
      auto storm =
          weatherAt(climate, location, 1512.8, 1. / 30, WeatherPreset::Storm);
      require(
          clear.cover == 0 && clear.cirrus == 0 && clear.fog == 0 &&
              clear.rain == 0 && clear.flashRadiance == 0,
          "clear preset removes all cloud, fog, precipitation and lightning");
      require(fair.cover > clear.cover && fair.cover < overcast.cover &&
                  overcast.stratus == 1,
              "fair and overcast have distinct physical coverage");
      require(fog.fog > normal.fog && fog.fogTop > 0,
              "fog preset supplies a low lying fog bank");
      require(storm.storm == 1 && storm.rain == 1 &&
                  storm.thickness > overcast.thickness,
              "forced storm supplies deep convection and precipitation");
      require(storm.noiseOffset.x == normal.noiseOffset.x &&
                  storm.regionalOffset.y == normal.regionalOffset.y &&
                  clear.cirrusOffset.z == normal.cirrusOffset.z,
              "presets preserve cloud positions and wind clocks");
      int forcedFlashes = 0;
      for (int i = 0; i < 7200; ++i)
        forcedFlashes +=
            weatherAt(climate, location, i / 30., 1. / 30, WeatherPreset::Storm)
                .flashRadiance > 0;
      require(forcedFlashes > 0,
              "forced storm has real lightning even in dry or cold biomes");
    }
    double wetCover = 0, dryCover = 0, wetStorm = 0, dryStorm = 0,
           coldStorm = 0;
    int changed = 0, open = 0, storm = 0, fog = 0, flashes = 0;
    for (int i = 0; i < 5000; ++i) {
      double t = 1790900000. + i * 171.;
      auto w = weatherAt(wet, location, t), d = weatherAt(dry, location, t),
           c = weatherAt(cold, location, t);
      wetCover += w.cover;
      dryCover += d.cover;
      wetStorm += w.storm;
      dryStorm += d.storm;
      coldStorm += c.storm;
      open += w.storm < .1;
      storm += w.storm > .2;
      fog += w.fog > .01;
      flashes += w.flashRadiance > 0;
      require(w.cover >= 0 && w.cover <= 1 && w.storm >= 0 && w.storm <= 1,
              "bounded weather");
      require(w.base > .1 && w.base + w.thickness < 12, "tropospheric clouds");
      require(w.noiseOffset.x >= 0 && w.noiseOffset.x < 1,
              "wrapped numeric noise offset");
      auto next = weatherAt(wet, location, t + .001),
           day = weatherAt(wet, location, t + 1800.);
      require(std::abs(next.cover - w.cover) < .00001,
              "weather does not jump at Unix-scale times");
      changed += std::abs(day.cover - w.cover) > .03;
    }
    std::cout << "Mean cover wet=" << wetCover / 5000
              << " dry=" << dryCover / 5000 << " storms=" << storm
              << " open=" << open << " fog=" << fog << " flashes=" << flashes
              << '\n';
    require(wetCover > dryCover * 1.8,
            "wet climates have substantially more cloud");
    require(wetStorm > dryStorm * 10 && coldStorm == 0,
            "deep convection favors warm humid biomes");
    require(storm > 30 && open > 4000,
            "rare tall storms preserve the usual giant view");
    require(fog > 100 && flashes > 0,
            "fog banks and exposure-integrated lightning occur");
    require(changed > 2000, "weather differs on consecutive solar days");
    double energy = 0;
    for (int i = 0; i < 30; ++i)
      energy += weather_detail::pulse(i / 30., 1. / 30, .017) / 30.;
    require(std::abs(energy - .08) < 1.e-12,
            "subframe flash preserves optical energy");
    for (double t : {0., 1800., 1790900000., 1.e10}) {
      auto a = weatherAt(wet, {.5, -pi}, t), b = weatherAt(wet, {.5, pi}, t);
      require(std::abs(a.cover - b.cover) < 1.e-10,
              "weather continuous across longitude seam");
    }
    SurfaceWorld world(WEATHER_ASSET_DIR "/moon.ggworld");
    for (auto preset : {WeatherPreset::Auto, WeatherPreset::Fair,
                        WeatherPreset::Fog, WeatherPreset::Storm}) {
      const auto warm =
          weatherAt({.8, 28., 0., .5}, {.2, .5}, 1790900000., 1. / 30, preset);
      const auto cold =
          weatherAt({.8, -35., 0., .5}, {.2, .5}, 1790900000., 1. / 30, preset);
      require(warm.cloudLiquid > .95 && warm.fogLiquid > .95,
              "warm low clouds retain liquid droplets for optical scattering");
      require(cold.cloudLiquid == 0. && cold.fogLiquid == 0.,
              "frozen clouds and fog do not produce liquid-water glories");
    }
    auto c = weatherClimate(world, world.location(162000));
    require(c.moisture >= 0 && c.moisture <= 1 && c.elevation >= 0 &&
                c.ocean >= 0 && c.ocean <= 1,
            "regional climate reads actual biome data");
    auto noise = weatherNoise();
    testNoiseGradients(noise);
    require(noise.size() == 64 * 64 * 64 * 4,
            "noise cache has bounded one-MiB storage");
    int min = 255, max = 0;
    for (auto v : noise) {
      min = std::min(min, int(v));
      max = std::max(max, int(v));
    }
    require(min < 10 && max > 240, "noise cache retains cloud shape contrast");
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
