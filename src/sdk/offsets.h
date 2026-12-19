#pragma once
#include <cstdint>

namespace off
{
    namespace fake_datamodel
    {
        inline constexpr std::uint64_t pointer        = 0x9C93EF8;
        inline constexpr std::uint64_t real_datamodel = 0x1F8;
    }

    namespace instance
    {
        inline constexpr std::uint64_t children_start = 0x70;
        inline constexpr std::uint64_t children_end   = 0x08;
        inline constexpr std::uint64_t name           = 0x68;
    }

    namespace players
    {
        inline constexpr std::uint64_t local_player = 0x118;
    }

    namespace player
    {
        inline constexpr std::uint64_t model_instance = 0x2D0;
    }

    namespace humanoid
    {
        inline constexpr std::uint64_t health             = 0x184;
        inline constexpr std::uint64_t max_health         = 0x1A0;
        inline constexpr std::uint64_t humanoid_root_part = 0x460;
    }

    namespace basepart
    {
        inline constexpr std::uint64_t primitive = 0x178;
    }

    namespace primitive
    {
        inline constexpr std::uint64_t position = 0xD4;
        inline constexpr std::uint64_t size     = 0x1C4;
        inline constexpr std::uint64_t rotation = 0xB0;
        inline constexpr std::uint64_t flags    = 0x1BE;
        inline constexpr std::uint64_t linear_velocity = 0xE0;
    }

    namespace visual_engine
    {
        inline constexpr std::uint64_t pointer     = 0x8E878F8;
        inline constexpr std::uint64_t view_matrix = 0x1B0;
        inline constexpr std::uint64_t dimensions  = 0xB10;
        inline constexpr std::uint64_t render_view = 0xC50;
    }

    namespace workspace
    {
        inline constexpr std::uint64_t current_camera = 0x4D0;
    }

    namespace camera
    {
        inline constexpr std::uint64_t cframe          = 0xC0;
        inline constexpr std::uint64_t rotation        = 0xC0;
        inline constexpr std::uint64_t position        = 0xE4;
        inline constexpr std::uint64_t camera_subject  = 0xB0;
        inline constexpr std::uint64_t camera_type     = 0x120;
        inline constexpr std::uint64_t field_of_view   = 0x128;
    }

    namespace primitive_flags
    {
        inline constexpr std::uint8_t anchored = 0x2;
    }

    namespace humanoid_walkspeed
    {
        inline constexpr std::uint64_t value = 0x1C8;
        inline constexpr std::uint64_t check = 0x39C;
    }

    namespace render_view
    {
        inline constexpr std::uint64_t visual         = 0x20;
        inline constexpr std::uint64_t lighting_valid = 0x278;
        inline constexpr std::uint64_t sky_valid      = 0x28D;
    }

    namespace lighting
    {
        inline constexpr std::uint64_t clock_time      = 0xB0;
        inline constexpr std::uint64_t ambient         = 0xB8;
        inline constexpr std::uint64_t color_shift_bot = 0xC4;
        inline constexpr std::uint64_t color_shift_top = 0xD0;
        inline constexpr std::uint64_t outdoor_ambient = 0xE8;
        inline constexpr std::uint64_t brightness      = 0x104;
        inline constexpr std::uint64_t exposure        = 0x110;
        inline constexpr std::uint64_t geo_latitude    = 0x120;
        inline constexpr std::uint64_t gradient_top    = 0x140;
        inline constexpr std::uint64_t light_color     = 0x14C;
        inline constexpr std::uint64_t light_dir       = 0x158;
        inline constexpr std::uint64_t source          = 0x164;
        inline constexpr std::uint64_t sun_pos         = 0x168;
        inline constexpr std::uint64_t moon_pos        = 0x174;
        inline constexpr std::uint64_t gradient_bot    = 0x180;
    }
}
