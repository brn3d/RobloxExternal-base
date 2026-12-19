#pragma once

#include "../../menu/imgui/imgui.h"
#include "../cache/cache.h"

namespace visuals::skeleton
{
    inline bool project(const float* m, const rbx::vector3& p, float sx, float sy,
        float vw, float vh, ImVec2& out)
    {
        const float cx = p.x * m[0] + p.y * m[1] + p.z * m[2] + m[3];
        const float cy = p.x * m[4] + p.y * m[5] + p.z * m[6] + m[7];
        const float cw = p.x * m[12] + p.y * m[13] + p.z * m[14] + m[15];

        if (cw < 0.1f)
            return false;

        const float inv = 1.0f / cw;
        out.x = (vw * 0.5f * (cx * inv) + vw * 0.5f) * sx;
        out.y = (-(vh * 0.5f) * (cy * inv) + vh * 0.5f) * sy;
        return true;
    }

    inline rbx::vector3 mul(const float* r, float x, float y, float z)
    {
        return { r[0] * x + r[1] * y + r[2] * z,
                 r[3] * x + r[4] * y + r[5] * z,
                 r[6] * x + r[7] * y + r[8] * z };
    }

    inline rbx::vector3 offset(const rbx::vector3& c, const float* r, float x, float y, float z)
    {
        const rbx::vector3 v = mul(r, x, y, z);
        return { c.x + v.x, c.y + v.y, c.z + v.z };
    }

    struct context
    {
        ImDrawList* dl;
        const float* view;
        float sx, sy, vw, vh;
        ImU32 col;
        float th;
    };

    inline void seg(const context& c, const rbx::vector3& a, const rbx::vector3& b)
    {
        ImVec2 sa, sb;
        if (!project(c.view, a, c.sx, c.sy, c.vw, c.vh, sa) ||
            !project(c.view, b, c.sx, c.sy, c.vw, c.vh, sb))
            return;

        c.dl->AddLine(sa, sb, IM_COL32(0, 0, 0, 210), c.th + 0.9f);
        c.dl->AddLine(sa, sb, c.col, c.th);
    }

    inline void draw(ImDrawList* dl, const cache::entity& e, const float* view, float vw, float vh,
        float sx, float sy, const rbx::vector3& shift, ImU32 col, float th)
    {
        if (!dl || !view || e.bone_count <= 0)
            return;

        int idx[cache::entity::bone_kinds];
        for (int i = 0; i < cache::entity::bone_kinds; ++i)
            idx[i] = -1;
        for (int b = 0; b < e.bone_count && b < cache::entity::max_bones; ++b)
            if (e.bone_prim[b] && e.bone_role[b] < cache::entity::bone_kinds)
                idx[e.bone_role[b]] = b;

        auto pos = [&](int b) -> rbx::vector3
        {
            return { e.bone_pos[b].x + shift.x, e.bone_pos[b].y + shift.y, e.bone_pos[b].z + shift.z };
        };
        auto sz = [&](int b) -> const rbx::vector3& { return e.bone_size[b]; };
        auto rot = [&](int b) -> const float* { return e.bone_rot[b]; };

        const context ctx{ dl, view, sx, sy, vw, vh, col, th };
        const int r6_torso = idx[15];

        if (r6_torso >= 0)
        {
            const int rb = idx[0], la = idx[16], ra = idx[17], ll = idx[18], rl = idx[19];
            const rbx::vector3 tc = pos(r6_torso);
            const float* tr = rot(r6_torso);
            const float hx = sz(r6_torso).x * 0.5f;
            const float hy = sz(r6_torso).y * 0.5f;
            const rbx::vector3 top = offset(tc, tr, 0.f, hy, 0.f);
            const rbx::vector3 bot = offset(tc, tr, 0.f, -hy, 0.f);

            const auto limb_top = [&](int part, const rbx::vector3& fallback) {
                if (part < 0 || !(sz(part).y > 0.f))
                    return fallback;
                return offset(pos(part), rot(part), 0.f, sz(part).y * 0.5f, 0.f);
            };

            const rbx::vector3 sh_l = offset(tc, tr, -hx, hy * 0.5f, 0.f);
            const rbx::vector3 sh_r = offset(tc, tr, hx, hy * 0.5f, 0.f);
            const rbx::vector3 hip_l = limb_top(ll, offset(tc, tr, -hx * 0.5f, -hy, 0.f));
            const rbx::vector3 hip_r = limb_top(rl, offset(tc, tr, hx * 0.5f, -hy, 0.f));

            seg(ctx, bot, top);
            seg(ctx, sh_l, sh_r);
            seg(ctx, hip_l, hip_r);

            if (rb >= 0 && sz(rb).y > 0.f)
            {
                const rbx::vector3 nb = offset(pos(rb), rot(rb), 0.f, -sz(rb).y * 0.5f, 0.f);
                seg(ctx, top, nb);
            }

            const auto limb = [&](int part, const rbx::vector3& j) {
                if (part < 0 || !(sz(part).y > 0.f))
                    return;
                seg(ctx, j, offset(pos(part), rot(part), 0.f, -sz(part).y * 0.5f, 0.f));
            };
            limb(la, sh_l);
            limb(ra, sh_r);
            limb(ll, hip_l);
            limb(rl, hip_r);
        }
        else
        {
            static constexpr int edges[][2] = {
                { 0, 1 }, { 1, 2 },
                { 1, 3 }, { 3, 4 }, { 4, 5 },
                { 1, 6 }, { 6, 7 }, { 7, 8 },
                { 2, 9 }, { 9, 10 }, { 10, 11 },
                { 2, 12 }, { 12, 13 }, { 13, 14 },
            };

            for (const auto& edge : edges)
            {
                const int a = idx[edge[0]], b = idx[edge[1]];
                if (a < 0 || b < 0)
                    continue;
                seg(ctx, pos(a), pos(b));
            }
        }
    }
}
