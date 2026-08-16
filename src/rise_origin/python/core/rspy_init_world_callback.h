// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#ifndef RSPY_INIT_WORLD_CALLBACK_H
#define RSPY_INIT_WORLD_CALLBACK_H

#include "common/rspy_common.h"
#include "common/rspy_python_function_holder.h"
#include "core/rspy_init_world_controller.h"

/*****************************************************************
 * World callback wrapper.
 *****************************************************************/

class RSPY_WorldCallback {
   public:
    std::shared_ptr<RS_WorldCallback> callback;
    explicit RSPY_WorldCallback(std::shared_ptr<RS_WorldCallback> callback)
        : callback(std::move(callback)) {}

    [[nodiscard]] std::string get_world_name() const { return callback->getWorldName(); }

    void set_callback(nb::callable py_callback) {
        // The holder is what the engine captures, so dropping it at interpreter exit empties this
        // side and the engine's side at once. The same holder backs get_callback, so it stays the
        // function Python set.
        _holder = RSPY_PythonFunctionHolder::make(std::move(py_callback));
        std::shared_ptr<RSPY_PythonFunctionHolder> holder = _holder;
        callback->setCallback([holder](
                                  RBigFloat time, std::vector<RS_WorldController> controllers
                              ) {
            if (!holder->isCallable()) return;
            nb::gil_scoped_acquire gil;
            auto scope = std::make_shared<RSPY_WorldCallbackScope>();
            nb::list controllers_list;
            for (auto &controller : controllers) {
                controllers_list.append(RSPY_WorldController(controller, scope));
            }
            try {
                holder->call(time, controllers_list);
            } catch (const nb::python_error &error) {
                nb::print(("Exception in world callback: " + std::string(error.what())).c_str());
            }
            scope->invalidate();
        });
    }

    void reset_callback() {
        if (_holder) _holder->drop();
        _holder.reset();
        callback->resetCallback();
    }

    [[nodiscard]] nb::object get_callback() const {
        return _holder ? _holder->getFunction() : nb::none();
    }

   private:
    std::shared_ptr<RSPY_PythonFunctionHolder> _holder;
};

/// Bind the rebindable world callback.
void initRSPYWorldCallback(nb::module_ &m);

#endif  // RSPY_INIT_WORLD_CALLBACK_H
