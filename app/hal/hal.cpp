/*
 * SPDX-FileCopyrightText: 2025 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal.h"
#include <memory>
#include <string>
#include <diagnostics.h>

/* -------------------------------------------------------------------------- */
/*                                  Singleton                                 */
/* -------------------------------------------------------------------------- */
// 提供一个可注入的全局单例

static std::unique_ptr<hal::HalBase> _hal_instance;
static constexpr char _tag[] = "hal";

hal::HalBase* hal::Get()
{
    if (!_hal_instance) {
        APP_LOGW(_tag, "getting null hal, auto inject base");
        _hal_instance = std::make_unique<HalBase>();
    }
    return _hal_instance.get();
}

void hal::Inject(std::unique_ptr<HalBase> hal)
{
    if (!hal) {
        APP_LOGE(_tag, "pass null hal");
        return;
    }

    // 销毁已有实例，储存新实例
    Destroy();
    _hal_instance = std::move(hal);

    // 看看何方神圣
    APP_LOGI(_tag, "injecting hal type: %s", _hal_instance->type().c_str());

    // 初始化
    APP_LOGI(_tag, "invoke init");
    _hal_instance->init();
    APP_LOGI(_tag, "hal injected");
}

void hal::Destroy()
{
    _hal_instance.reset();
}

bool hal::Check()
{
    if (_hal_instance) {
        return true;
    }
    return false;
}
