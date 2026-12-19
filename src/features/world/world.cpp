#include "world.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>

#include "../cache/cache.h"
#include "memory.h"
#include "offsets.h"
#include "rbx.h"

namespace
{
    std::atomic<bool> g_running{ false };
    std::atomic<bool> g_brightness_on{ false };
    std::atomic<float> g_brightness{ 3.0f };
    std::atomic<bool> g_exposure_on{ false };
    std::atomic<float> g_exposure{ 0.0f };
    std::atomic<bool> g_ambient_on{ false };
    std::atomic<float> g_ambient_r{ 0.55f };
    std::atomic<float> g_ambient_g{ 0.60f };
    std::atomic<float> g_ambient_b{ 0.80f };
    std::atomic<bool> g_time_on{ false };
    std::atomic<float> g_clock{ 12.0f };
    std::atomic<bool> g_fov_on{ false };
    std::atomic<float> g_fov{ 90.0f };
    std::thread worker;

    using clk = std::chrono::steady_clock;

    enum SlotId
    {
        kClock, kBright, kExposure, kAmbient, kOutdoor, kShiftTop, kShiftBot,
        kGradTop, kGradBot, kLightColor, kSunPos, kMoonPos, kLightDir, kSource,
        kSlotCount
    };

    enum ClockKind
    {
        kClockAuto, kClockFloat, kClockDouble
    };

    struct Slot
    {
        std::uintptr_t addr = 0;
        unsigned char orig[12]{};
        int len = 0;
        bool saved = false;
        unsigned char last[12]{};
        int last_len = -1;
        clk::time_point at{};
    };
    Slot g_slot[kSlotCount];

    std::uintptr_t g_light = 0;
    clk::time_point g_resolved{};
    clk::time_point g_applied{};
    ClockKind g_clock_kind = kClockAuto;

    void put(SlotId id, std::uintptr_t addr, const void* v, int len)
    {
        if (!addr)
            return;

        Slot& s = g_slot[id];
        if (s.saved && s.addr != addr)
            s.saved = false;

        if (!s.saved)
        {
            if (!mem.read_raw(addr, s.orig, (std::size_t)len))
                return;
            s.addr = addr;
            s.len = len;
            s.saved = true;
        }

        const auto now = clk::now();
        if (s.last_len == len &&
            std::memcmp(s.last, v, static_cast<std::size_t>(len)) == 0 &&
            now - s.at < std::chrono::seconds(1))
            return;

        if (mem.write_raw(addr, v, (std::size_t)len))
        {
            std::memcpy(s.last, v, static_cast<std::size_t>(len));
            s.last_len = len;
            s.at = now;
        }
    }

    void restore(SlotId id)
    {
        Slot& s = g_slot[id];
        if (!s.saved)
            return;
        mem.write_raw(s.addr, s.orig, (std::size_t)s.len);
        s.saved = false;
    }

    void put_f(SlotId id, std::uintptr_t addr, float v)
    {
        put(id, addr, &v, 4);
    }

    void put_c(SlotId id, std::uintptr_t addr, float r, float g, float b)
    {
        const float c[3] = { r, g, b };
        put(id, addr, c, 12);
    }

    struct vec3
    {
        float x = 0.f;
        float y = 0.f;
        float z = 0.f;
    };

    vec3 operator+(const vec3& a, const vec3& b)
    {
        return { a.x + b.x, a.y + b.y, a.z + b.z };
    }

    vec3 operator*(const vec3& a, float s)
    {
        return { a.x * s, a.y * s, a.z * s };
    }

    float dot(const vec3& a, const vec3& b)
    {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    vec3 cross(const vec3& a, const vec3& b)
    {
        return { a.y * b.z - a.z * b.y,
                 a.z * b.x - a.x * b.z,
                 a.x * b.y - a.y * b.x };
    }

    vec3 normalized(const vec3& v)
    {
        const float l = std::sqrt(dot(v, v));
        return l > 1e-6f ? vec3{ v.x / l, v.y / l, v.z / l } : vec3{};
    }

    constexpr float k_pi = 3.1415927f;
    constexpr float k_hour = 3600.0f;
    constexpr float k_day = 86400.0f;
    constexpr float k_sunrise = 6.0f * k_hour;
    constexpr float k_sunset = 18.0f * k_hour;
    constexpr float k_solar_year = 365.2564f * k_day;
    constexpr float k_half_year = 182.6282f;

    float deg_to_rad(float deg)
    {
        return deg * (k_pi / 180.0f);
    }

    vec3 spline(float t, const float* times, const vec3* colors, int count)
    {
        if (count <= 0)
            return { 1.f, 1.f, 1.f };
        if (t <= times[0])
            return colors[0];
        if (t >= times[count - 1])
            return colors[count - 1];
        for (int i = 0; i < count - 1; ++i)
        {
            if (t < times[i] || t > times[i + 1])
                continue;
            const float span = times[i + 1] - times[i];
            const float a = span > 0.f ? (t - times[i]) / span : 0.f;
            return colors[i] * (1.f - a) + colors[i + 1] * a;
        }
        return colors[0];
    }

    vec3 rotate_axis_angle(const vec3& v, const vec3& axis, float angle)
    {
        const float c = std::cos(angle), s = std::sin(angle);
        return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.f - c));
    }

    vec3 true_sun_position(float source_angle, float abs_seconds, float latitude_deg)
    {
        const vec3 sun{ std::sin(source_angle), -std::cos(source_angle), 0.f };
        const float day_of_year = (abs_seconds - std::floor(abs_seconds / k_solar_year) * k_solar_year) / k_day;
        const float sun_offset = -deg_to_rad(23.5f) * std::cos(k_pi * (day_of_year - k_half_year) / k_half_year)
            - deg_to_rad(latitude_deg);
        const vec3 axis = normalized(cross(vec3{ 0.f, 0.f, 1.f }, sun));
        return rotate_axis_angle(sun, axis, sun_offset);
    }

    vec3 gradient_top(float t)
    {
        static const float times[] = {
            0.0f, k_sunrise - 2.0f * k_hour, k_sunrise - k_hour, k_sunrise - k_hour * 0.5f,
            k_sunrise, k_sunrise + k_hour, k_sunset - k_hour, k_sunset,
            k_sunset + k_hour / 3.0f, k_day
        };
        static const vec3 colors[] = {
            { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.07f, 0.07f, 0.1f }, { 0.2f, 0.15f, 0.01f },
            { 0.2f, 0.15f, 0.01f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }, { 0.4f, 0.2f, 0.05f },
            { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }
        };
        return spline(t, times, colors, 10);
    }

    vec3 gradient_bottom(float t)
    {
        static const float times[] = {
            0.0f, k_sunrise - 3.0f * k_hour, k_sunrise - 2.0f * k_hour, k_sunrise - k_hour * 0.5f,
            k_sunrise, k_sunrise + k_hour, k_sunset - k_hour, k_sunset,
            k_sunset + k_hour / 3.0f, k_sunset + 2.0f * k_hour, k_sunset + 3.0f * k_hour, k_day
        };
        static const vec3 colors[] = {
            { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.21f, 0.21f, 0.28f }, { 0.4f, 0.3f, 0.3f },
            { 0.3f, 0.2f, 0.3f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }, { 0.4f, 0.3f, 0.2f },
            { 0.3f, 0.2f, 0.3f }, { 0.3f, 0.2f, 0.3f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }
        };
        return spline(t, times, colors, 12);
    }

    vec3 light_color(float t)
    {
        const vec3 day{ 0.75f, 0.75f, 0.75f };
        static const float times[] = {
            0.0f, k_sunrise - k_hour, k_sunrise, k_sunrise + k_hour * 0.25f,
            k_sunrise + k_hour, k_sunset - k_hour, k_sunset - k_hour * 0.5f,
            k_sunset, k_sunset + k_hour * 0.5f, k_day
        };
        static const vec3 colors[] = {
            { 0.2f, 0.2f, 0.2f }, { 0.1f, 0.1f, 0.1f }, { 0.0f, 0.0f, 0.0f }, { 0.6f, 0.6f, 0.0f },
            day, day, { 0.1f, 0.1f, 0.075f }, { 0.1f, 0.05f, 0.05f }, { 0.1f, 0.1f, 0.1f }, { 0.2f, 0.2f, 0.2f }
        };
        return spline(t, times, colors, 10);
    }

    void apply_clock_time(std::uintptr_t L, float hours)
    {
        const float seconds = hours * k_hour;
        const float time_of_day = seconds - std::floor(seconds / k_day) * k_day;
        const float source_angle = (time_of_day * 2.f * k_pi) / k_day;
        const float latitude = mem.read<float>(L + off::lighting::geo_latitude);
        const vec3 sun = true_sun_position(source_angle, seconds, latitude);
        const vec3 moon = sun * -1.f;
        const bool day = sun.y > -0.3f;
        const vec3 light_dir = day ? sun : moon;
        const unsigned source = day ? 0u : 1u;

        const vec3 gt = gradient_top(time_of_day);
        const vec3 gb = gradient_bottom(time_of_day);
        const vec3 lc = light_color(time_of_day);

        put_c(kGradTop, L + off::lighting::gradient_top, gt.x, gt.y, gt.z);
        put_c(kGradBot, L + off::lighting::gradient_bot, gb.x, gb.y, gb.z);
        put_c(kLightColor, L + off::lighting::light_color, lc.x, lc.y, lc.z);
        put_c(kSunPos, L + off::lighting::sun_pos, sun.x, sun.y, sun.z);
        put_c(kMoonPos, L + off::lighting::moon_pos, moon.x, moon.y, moon.z);
        put_c(kLightDir, L + off::lighting::light_dir, light_dir.x, light_dir.y, light_dir.z);
        put(kSource, L + off::lighting::source, &source, 4);
    }

    std::uintptr_t g_rv = 0;

    bool plausible(std::uintptr_t p)
    {
        return p >= 0x10000 && p <= 0x00007FFFFFFFFFFF;
    }

    void force_lighting_dirty()
    {
        const std::uintptr_t base = mem.base();
        if (!base)
            return;

        const std::uintptr_t ve = mem.read<std::uintptr_t>(base + off::visual_engine::pointer);
        if (!plausible(ve))
            return;

        std::uintptr_t rv = g_rv;
        if (!plausible(rv) || mem.read<std::uintptr_t>(rv + off::render_view::visual) != ve)
        {
            rv = mem.read<std::uintptr_t>(ve + off::visual_engine::render_view);
            if (!plausible(rv) || mem.read<std::uintptr_t>(rv + off::render_view::visual) != ve)
            {
                g_rv = 0;
                return;
            }
            g_rv = rv;
        }

        mem.write<bool>(rv + off::render_view::lighting_valid, false);
        mem.write<bool>(rv + off::render_view::sky_valid, false);
    }

    void resolve()
    {
        const auto now = clk::now();
        if (g_light && now - g_resolved < std::chrono::seconds(1))
            return;
        g_resolved = now;

        std::uintptr_t light = 0;
        const auto snap = cache::get();
        const std::uintptr_t dm = snap ? snap->datamodel : 0;
        if (valid_addr(dm))
        {
            const rbx::instance found = rbx::find_child(rbx::instance{ dm }, "Lighting");
            light = found.address;
        }

        if (light != g_light)
            g_clock_kind = kClockAuto;
        g_light = light;
    }

    void run_once()
    {
        static bool was_any = false;

        const bool brightness_on = g_brightness_on.load(std::memory_order_relaxed);
        const float brightness = g_brightness.load(std::memory_order_relaxed);
        const bool exposure_on = g_exposure_on.load(std::memory_order_relaxed);
        const float exposure = g_exposure.load(std::memory_order_relaxed);
        const bool ambient_on = g_ambient_on.load(std::memory_order_relaxed);
        const float ar = g_ambient_r.load(std::memory_order_relaxed);
        const float ag = g_ambient_g.load(std::memory_order_relaxed);
        const float ab = g_ambient_b.load(std::memory_order_relaxed);
        const bool time_on = g_time_on.load(std::memory_order_relaxed);
        const float clock_time = g_clock.load(std::memory_order_relaxed);

        const bool any = brightness_on || exposure_on || ambient_on || time_on;
        if (!any && !was_any)
            return;
        if (!mem.attached())
            return;

        const auto now = clk::now();
        if (now - g_applied < std::chrono::milliseconds(100))
            return;
        g_applied = now;
        was_any = any;

        resolve();
        if (!g_light)
            return;
        const std::uintptr_t L = g_light;

        auto colour = [&](SlotId id, std::uint64_t offset)
        {
            if (ambient_on)
                put_c(id, L + offset, ar, ag, ab);
            else
                restore(id);
        };

        colour(kAmbient, off::lighting::ambient);
        colour(kOutdoor, off::lighting::outdoor_ambient);
        colour(kShiftTop, off::lighting::color_shift_top);
        colour(kShiftBot, off::lighting::color_shift_bot);

        if (!time_on)
        {
            colour(kGradTop, off::lighting::gradient_top);
            colour(kGradBot, off::lighting::gradient_bot);
        }

        if (brightness_on)
            put_f(kBright, L + off::lighting::brightness, brightness);
        else
            restore(kBright);

        if (exposure_on)
            put_f(kExposure, L + off::lighting::exposure, exposure);
        else
            restore(kExposure);

        if (time_on)
        {
            const std::uintptr_t a = L + off::lighting::clock_time;
            if (g_clock_kind == kClockAuto)
            {
                const double d = mem.read<double>(a);
                const float f = mem.read<float>(a);
                if (std::isfinite(d) && d > 1e-3 && d <= 24.01)
                    g_clock_kind = kClockDouble;
                else if (std::isfinite(f) && f >= 0.f && f <= 24.01f && (f > 1e-3f || d == 0.0))
                    g_clock_kind = (d == 0.0 && f == 0.f) ? kClockAuto : kClockFloat;
            }
            if (g_clock_kind == kClockFloat)
            {
                put_f(kClock, a, clock_time);
            }
            else
            {
                const double v = static_cast<double>(clock_time);
                put(kClock, a, &v, 8);
            }
            apply_clock_time(L, clock_time);
        }
        else
        {
            restore(kClock);
        }

        force_lighting_dirty();
    }

    bool g_fov_saved = false;
    bool g_fov_deg = false;
    float g_fov_orig = 0.0f;
    std::uintptr_t g_fov_cam = 0;
    std::uintptr_t g_last_cam = 0;
    float g_last_fov_v = 0.0f;
    bool g_fov_have = false;
    clk::time_point g_fov_at{};

    void restore_fov()
    {
        if (g_fov_saved && g_fov_cam && mem.attached())
            mem.write<float>(g_fov_cam + off::camera::field_of_view, g_fov_orig);
        g_fov_saved = false;
        g_fov_cam = 0;
    }

    void run_fov()
    {
        if (!g_fov_on.load(std::memory_order_relaxed))
        {
            if (g_fov_saved)
                restore_fov();
            return;
        }
        if (!mem.attached())
            return;

        const auto snap = cache::get();
        const std::uintptr_t cam = snap ? snap->camera : 0;
        if (!valid_addr(cam))
            return;

        if (!g_fov_saved || g_fov_cam != cam)
        {
            restore_fov();
            float orig = mem.read<float>(cam + off::camera::field_of_view);
            g_fov_deg = orig > 3.3f;
            if (!(orig > 0.05f && orig < 200.f))
            {
                g_fov_deg = false;
                orig = 70.f * 0.01745329252f;
            }
            g_fov_orig = orig;
            g_fov_cam = cam;
            g_fov_saved = true;
        }

        const float want = g_fov.load(std::memory_order_relaxed);
        const float v = g_fov_deg ? want : want * 0.01745329252f;

        const auto now = clk::now();
        if (g_fov_have && g_last_cam == cam && g_last_fov_v == v &&
            now - g_fov_at < std::chrono::milliseconds(500))
            return;
        mem.write<float>(cam + off::camera::field_of_view, v);
        g_last_cam = cam;
        g_last_fov_v = v;
        g_fov_have = true;
        g_fov_at = now;
    }

    void run()
    {
        while (g_running.load(std::memory_order_relaxed))
        {
            run_once();
            run_fov();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        if (mem.attached())
        {
            for (int i = 0; i < kSlotCount; ++i)
                restore(static_cast<SlotId>(i));
            force_lighting_dirty();
        }
        restore_fov();
    }
}

namespace world
{
    void start()
    {
        if (g_running.exchange(true))
            return;
        worker = std::thread(run);
    }

    void stop()
    {
        if (!g_running.exchange(false))
            return;
        if (worker.joinable())
            worker.join();
    }

    void set_brightness(bool on, float value)
    {
        g_brightness_on.store(on, std::memory_order_relaxed);
        g_brightness.store(value, std::memory_order_relaxed);
    }

    void set_exposure(bool on, float value)
    {
        g_exposure_on.store(on, std::memory_order_relaxed);
        g_exposure.store(value, std::memory_order_relaxed);
    }

    void set_ambient(bool on, float r, float g, float b)
    {
        g_ambient_on.store(on, std::memory_order_relaxed);
        g_ambient_r.store(r, std::memory_order_relaxed);
        g_ambient_g.store(g, std::memory_order_relaxed);
        g_ambient_b.store(b, std::memory_order_relaxed);
    }

    void set_time(bool on, float hours)
    {
        g_time_on.store(on, std::memory_order_relaxed);
        g_clock.store(hours, std::memory_order_relaxed);
    }

    void set_fov(bool on, float degrees)
    {
        g_fov_on.store(on, std::memory_order_relaxed);
        g_fov.store(degrees, std::memory_order_relaxed);
    }
}
