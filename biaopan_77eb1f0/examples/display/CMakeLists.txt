# 1. 指定运行此配置文件所需的 CMake 最低版本
cmake_minimum_required(VERSION 3.16)

# 2. 引入 ESP-IDF 的构建系统核心配置
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# 3. 定义你的项目名称
project(display)