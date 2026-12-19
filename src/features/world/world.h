#pragma once

namespace world
{
    void start();
    void stop();

    void set_brightness(bool on, float value);
    void set_exposure(bool on, float value);
    void set_ambient(bool on, float r, float g, float b);
    void set_time(bool on, float hours);
    void set_fov(bool on, float degrees);
}
