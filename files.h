#pragma once

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <iostream>
#include <print>
#include <vector>

#include <fcntl.h>
#include <libgen.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

// Gestion de rutas
std::string get_work_dir_path();
std::string get_fifo_path();
std::string get_pid_file_path();
std::expected<std::string, std::system_error> get_absolute_path(const std::string& path);

// Utilidades de archivo
bool file_exists(const std::string& path);
bool is_regular_file(const std::string& path);
bool is_directory(const std::string& path);
std::string get_current_dir();
std::string get_filename(const std::string& path);
