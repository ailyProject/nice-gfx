#pragma once

// Bind the exported page descriptors and input adapter to this sketch's runtime.
#define htmlui wio_fieldlab_ui
#include <UI/Input.h>
#include "ui.h"
#undef htmlui

namespace wio_ui = nice_gfx::wio_fieldlab_ui;
