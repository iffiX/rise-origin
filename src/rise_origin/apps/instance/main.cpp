// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <boost/algorithm/string/case_conv.hpp>
#include <boost/filesystem.hpp>
#include <boost/program_options.hpp>
#include <iostream>

#include "rise_origin/rise_origin.h"
#include "rise_origin/utils/string/rs_format.h"
#include "rise_origin/utils/time/rs_timer.h"

namespace fs = boost::filesystem;
namespace po = boost::program_options;
using namespace std;
using namespace fmt;
using namespace rise;

#define APP_DESCRIPTION                     \
    "RiseOrigin Simulator\n\n"              \
    "Typical Usage:\n"                      \
    "  rise_origin_main -i <data_path>\n\n" \
    "Allowed options"

int main(int argc, char **argv) {
    // Common, everyday options.
    po::options_description general_options("General options");
    general_options.add_options()            //
            ("help,h", "produce help message")  //
            ("input,i", po::value<string>(), "Input directory with env.rsc and robot.rsc files")
            ("device,d", po::value<string>()->default_value("cpu"), "Device: 'cpu' or 'cuda:N'")
            ("max_time,m", po::value<double>()->default_value(1000000), "Max simulation time (seconds)")
            ("record_size,r", po::value<int>()->default_value(5), "Record buffer size")
            ("save_record,S", po::value<int>()->default_value(1), "Save records (0|1)")
            ("log_level,l", po::value<string>()->default_value("info"),
             "Log level: err, warn, info, debug, trace");

    // Serving the world to remote clients.
    po::options_description remote_options("Remote options");
    remote_options.add_options()  //
        ("remote", "serve the world to remote clients")(
            "remote_address", po::value<string>()->default_value("0.0.0.0"), "Address to listen on"
        )("remote_port", po::value<int>()->default_value(5800), "Port to listen on")(
            "remote_account",
            po::value<vector<string>>(),
            "Account a client connects under, as name:password; repeat for more"
        )(
            "remote_administrator",
            po::value<vector<string>>(),
            "Administrator account, as name:password; repeat for more"
        )("remote_is_asynchronous", "never wait for a client's control, send the latest and go on")(
            "remote_is_encoding", "compress the fields and video encode the camera color"
        );

    // Advanced solver-tuning knobs.
    po::options_description tuning_options("Solver tuning options (advanced)");
    tuning_options.add_options()  //
        ("compute_accuracy",
         po::value<string>()->default_value("float32"),
         "Simulation compute accuracy (float32 | float64)")(
            "memory_accuracy",
            po::value<string>()->default_value("float32"),
            "Simulation memory accuracy (float32 | float64)"
        );

    po::options_description desc(APP_DESCRIPTION);
    desc.add(general_options).add(remote_options).add(tuning_options);

    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, desc), vm);
    po::notify(vm);

    if (vm.count("help") || !vm.count("input")) {
        cout << desc << "\n";
        return 1;
    }

    fs::path input(vm["input"].as<string>());

    if (!fs::is_directory(input)) {
        cerr << "Error: input directory not found\n";
        return 1;
    }

    // Parse device
    RS_DeviceLocation device;
    string device_str = vm["device"].as<string>();
    if (device_str == "cpu") {
        device = {RSE_DEVICE_TYPE_CPU, 0};
    } else if (device_str.find("cuda:") == 0) {
        device.type = RSE_DEVICE_TYPE_CUDA;
        device.id = stoul(device_str.substr(5));
    } else {
        cerr << "Error: invalid device: " << device_str << "\n";
        return 1;
    }

    RiseOrigin rise(device);

    // Load rsc files
    vector<string> rsc_files;
    for (auto &file : fs::directory_iterator(input)) {
        auto extension = boost::algorithm::to_lower_copy(file.path().extension().string());
        if (extension == ".rsct" || extension == ".rscb") {
            rsc_files.push_back(file.path().string());
        }
    }

    if (rsc_files.empty()) {
        cerr << "Error: no .rsct or .rscb files found in input directory\n";
        return 1;
    }

    // Load config from files
    std::cout << "Loading world...";
    RS_Timer timer;
    rsc::RSC_World world;
    world.assembleFrom(rsc_files);
    std::cout << "loaded in: " << timer.elapsedTimeString() << std::endl;

    // CLI flags override the world's simulation settings.
    auto &runtime = world.simulation->runtime;
    runtime.record_buffer_size = vm["record_size"].as<int>();
    runtime.max_time = vm["max_time"].as<double>();
    runtime.is_save_record = static_cast<bool>(vm["save_record"].as<int>());
    runtime.compute_accuracy = vm["compute_accuracy"].as<string>() == "float64" ? RSE_FLOAT_64
                                                                                : RSE_FLOAT_32;
    runtime.memory_accuracy = vm["memory_accuracy"].as<string>() == "float64" ? RSE_FLOAT_64
                                                                              : RSE_FLOAT_32;
    runtime.log_level = vm["log_level"].as<string>();

    if (vm.count("remote")) {
        auto &remote = world.simulation->remote;
        remote.is_enabled = true;
        remote.bind_address = vm["remote_address"].as<string>();
        remote.port = vm["remote_port"].as<int>();
        remote.is_synchronous = vm.count("remote_is_asynchronous") == 0;
        remote.codec.is_encoding_enabled = vm.count("remote_is_encoding") > 0;

        // Accounts given here replace the ones the world carries.
        const pair<const char *, rsc::RSE_SimulationUserType> account_options[] = {
            {"remote_account", rsc::RSE_SIMULATION_USER_TYPE_REGULAR},
            {"remote_administrator", rsc::RSE_SIMULATION_USER_TYPE_ADMINISTRATOR},
        };
        rsc::RSC_SimulationUserAuthenticationConstant authentication;
        for (const auto &[option, type] : account_options) {
            if (!vm.count(option)) continue;
            for (const string &text : vm[option].as<vector<string>>()) {
                size_t colon = text.find(':');
                if (colon == string::npos || colon == 0) {
                    cerr << "Error: an account is written name:password, got: " << text << "\n";
                    return 1;
                }
                rsc::RSC_SimulationUserAuthenticationConstant::Account account;
                account.name = text.substr(0, colon);
                account.password = text.substr(colon + 1);
                account.type = type;
                authentication.accounts.push_back(account);
            }
        }
        if (!authentication.accounts.empty()) {
            world.simulation->user.authentication = authentication;
        }
        cout << "Serving on " << remote.bind_address << ":" << remote.port << "\n";
    }

    // Start the world
    auto [handle, callback] = rise.hello(world);

    handle->waitForEnd();
    auto status = handle->getStatus();
    cout << "World ended with status: " << enumToString(status) << "\n";
    return status == RSE_WORLD_END_SUCCESS ? 0 : 1;
}
