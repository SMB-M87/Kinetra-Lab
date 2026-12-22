#pragma once

namespace kinetra {
class Runtime;
}

namespace dotio {
class Application;
void draw_plan_sketch_under(kinetra::Runtime &runtime, Application &application);
void draw_plan_sketch_over(kinetra::Runtime &runtime, Application &application);
}
