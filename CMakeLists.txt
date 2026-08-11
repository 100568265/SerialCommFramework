# CMakeLists.txt

# 最低CMake版本要求
cmake_minimum_required(VERSION 3.14)

# 项目名和语言
project(SerialSimulator CXX)

# C++标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 编译警告
add_compile_options(-Wall -Wextra)

# 生成可执行文件
# add_executable(目标名 源文件...)
add_executable(SPI_sim
    src/main.cpp
    src/chassis_driver.cpp
)

# 链接库
# target_link_libraries(目标名 库名...)
target_link_libraries(SPI_sim
    pthread    # Linux线程库
)

# 头文件搜索路径
target_include_directories(SPI_sim
    PRIVATE include/  # PRIVATE：只有serial_sim自己用
)