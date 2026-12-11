# Mandrill

<img align="right" width="128" height="128" src="https://rikardolajos.github.io/Mandrill/icon.png" alt=" " onerror="this.remove()">

This is an education and research graphics framework written and used at Lund University.
Mandrill uses the Vulkan API and lightly abstracts some of its most commonly used features without restricting the low-level controll offered by using Vulkan.
This repository contains the main framework together with some sample apps that are located in the `app` folder.
New apps can be created in the same folder, but it is recommened to create a new repository for each project or application, and accessing the Mandrill framework as a submodule.

Mandrill uses [GLFW](https://github.com/glfw/glfw) for window handling and [Dear ImGUI](https://github.com/ocornut/imgui) for user interaction through an immediate mode user interface.
Image loading is provided through [stb](https://github.com/nothings/stb).

## API Reference

The Mandrill API reference is available on the GitHub Pages site: [Mandrill API](https://rikardolajos.github.io/Mandrill/)

## Requirements

To build Mandrill you need:

- [Git](https://git-scm.com/), to clone the repo and its submodules.
- [CMake](https://cmake.org/) 3.24 or newer.
- A C++20 compiler. Mandrill is built with MSVC (Visual Studio 2022) on Windows, GCC on Linux and AppleClang on macOS.
- The [Vulkan SDK](https://vulkan.lunarg.com/sdk/home), version 1.4 or newer. Mandrill compiles shaders with `glslc` and links against `shaderc_combined`, both of which come with the SDK.
- An internet connection when CMake configures the project for the first time, as the sample resources (models and textures) are downloaded then.

To run Mandrill you need a GPU with a Vulkan 1.4 driver that supports `bufferDeviceAddress`, `synchronization2`, `dynamicRendering` and `pushDescriptor`.
Ray tracing (`VK_KHR_acceleration_structure` and `VK_KHR_ray_tracing_pipeline`) is optional, and is only needed by the ray tracing apps.

### Windows

When installing the Vulkan SDK, also select the **Shader Toolchain Debug Symbols - 64-bit** component.
Debug builds link against the debug version of the shader libraries (`shaderc_combinedd.lib`), which is only installed with that component, so without it only Release builds will link.
If the SDK is already installed, add the component by running the SDK's `maintenancetool.exe` (found in the SDK folder, e.g. `C:\VulkanSDK\<version>`).

### Linux

GLFW needs the X11 and Wayland development packages. On Debian and Ubuntu:

	sudo apt install libwayland-dev libxkbcommon-dev xorg-dev

### Optional

- [OpenVDB](https://www.openvdb.org/), for loading volumes (see [OpenVDB](#openvdb) below).
- [Doxygen](https://www.doxygen.nl/), for building the API documentation locally.
- Python with PyTorch, NumPy and Pillow, for training networks for the NeuralNetwork app.

## Build

Clone the repo, and make sure to also initialize the submodules:

	git clone --recurse-submodules https://github.com/rikardolajos/Mandrill.git

If you cloned the repo but forgot to initialize the submodules, use:

	git submodule update --init --recursive

This project uses CMake to generate project files, and has been tested on Windows with Visual Studio, on Linux with Make and on macOS.

### Windows

Use Visual Studio's internal CMake support for setting up the project: after cloning the git repo as instructed above, start Visual studio and pick `Open a local folder` and pick the folder where the repo was cloned to.
Compile all targets with `Ctrl + Shift + B`, and use the dropdown menu with the green triangle to run a compiled application.

### Linux
On Linux, use the CMake command line interface to setup the project.
Navigate to the folder where the repo resides:

	cd Mandrill

Create a build folder:

	mkdir build

Change into the build folder and initialize CMake:

	cd build
	cmake ..

To build and compile the project use:

	cmake --build .

To run the project, change to the binary output folder and run a executable file:

	cd bin
	./SampleApp.bin

### macOS
Build with the CMake command line interface, exactly as described for Linux above. The [Vulkan SDK](https://vulkan.lunarg.com/sdk/home) must be installed, as on the other platforms.

Mandrill needs a Vulkan 1.4 driver, and has been tested on macOS with the KosmicKrisp driver.
Mandrill does not enable the portability enumeration that MoltenVK, the driver otherwise bundled with the Vulkan SDK, needs in order to be listed, so MoltenVK devices will not show up.
Apple GPUs support neither geometry shaders nor wide lines, so those features are left disabled on macOS.

## Setting up a new project with Mandrill as submodule

To setup a new repository that uses Mandrill, follow these steps.
Create a new folder and initialize git in it:

	mkdir Example
	cd Example
	git init

Add Mandrill as a submodule:

	git submodule add https://github.com/rikardolajos/Mandrill.git

Initialize Mandrill and its submodules:

	git submodule update --init --recursive

Now add a `CMakeLists.txt` file to your repo with the following:

	cmake_minimum_required(VERSION 3.13)

	set(CMAKE_CXX_STANDARD 20)
	set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

	project("Example" VERSION 1.0.0)

	set(MANDRILL_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

	find_package(Vulkan REQUIRED COMPONENTS glslc)
	include_directories(${Vulkan_INCLUDE_DIRS})
	link_libraries(${Vulkan_LIBRARIES})

	set(MANDRILL_EXCLUDE_APPS ON)
	include_directories(Mandrill/src)
	include_directories(Mandrill/src/External)
	include_directories(Mandrill/submodules/glm)
	include_directories(src)

	add_subdirectory(Mandrill)
	add_subdirectory(src)

Create a folder for your source files:

	mkdir src

Then add a second `CMakeLists.txt` in `src` with the following:

	add_mandrill_executable(Example)

	target_sources(Example PRIVATE
		"Example.cpp"
	)

	add_shaders(Example
		"VertexShader.vert"
		"FragmentShader.frag"
	)

To get started, you can copy any of the applications in `Mandrill/app` to your project folder.
For instance:
	
	cp Mandrill/app/SampleApp/SampleApp.cpp src/Example.cpp
	cp Mandrill/app/SampleApp/VertexShader.vert src/VertexShader.vert
	cp Mandrill/app/SampleApp/FragmentShader.frag src/FragmentShader.frag

(On Windows, use `copy` instead of `cp`.)

Remember that if you copy from like this, the paths to the shader files have to be changed in `Example.cpp`.

From:

	shaderDesc.emplace_back("SampleApp/VertexShader.vert", "main", VK_SHADER_STAGE_VERTEX_BIT);
	shaderDesc.emplace_back("SampleApp/FragmentShader.frag", "main", VK_SHADER_STAGE_FRAGMENT_BIT);

To:

	shaderDesc.emplace_back("Example/VertexShader.vert", "main", VK_SHADER_STAGE_VERTEX_BIT);
	shaderDesc.emplace_back("Example/FragmentShader.frag", "main", VK_SHADER_STAGE_FRAGMENT_BIT);

Then follow the build instructions above (from after the submodules are initialized).
To use OpenVDB installed with vcpkg, your project also has to set the vcpkg toolchain, see [OpenVDB](#openvdb) below.

## Apps

The applications provided in this repository can be found in the `app` folder, and showcase different ways of using Mandrill.

### SampleApp

This is a minimal app, with rendering of a single textured billboard.
Custom vertex and index buffers are used to draw the mesh, and the Mandrill descriptor abstraction is used. 

### HeadlessSample

This is SampleApp rendered without a window.
Passing `nullptr` instead of a window to `Device` gives a headless device: no surface is created, the swapchain extension is left out and GLFW is never initialized, so the app runs where no display is available.
Since there is nothing to present to, the app does not inherit `App` at all – it owns its own render loop built on `Helpers::cmdBegin()` and `Helpers::cmdEnd()`, and the resolution and format come from the `Pass` rather than from a swapchain.
The last frame is written to `HeadlessSample.png` with `Image::saveToPNG()`, which is what takes the place of the screenshots `App` grabs from the swapchain.
Resolution and frame count can be given on the command line:

	./HeadlessSample.bin 1920 1080 120

(On Windows, run `HeadlessSample.exe` instead.)

### SceneViewer

The scene viewer uses the `Scene.cpp` scene abstraction that allows for loading meshes from Wavefront OBJ files.
To upload the scene from host (CPU) to device (GPU), the scene has to be compiled and synced to device.
See the `loadScene()` function and the `Scene.h` documentation for proper use.
The scene has a predetermined set of descritors that are used for rendering materials and so on.

### SDF

This application implements a basic signed distance field (SDF) renderer.
Rendering is done using a fullscreen triangle pair, and the SDF is sampled in the fragment shader.

### ComputeParticles

This application shows how to use a compute shader with the `ComputePipeline.cpp` abstraction.
A compute shader advances a particle simulation in a storage buffer, and a graphics pipeline then draws the same buffer as additively blended point sprites, reading the positions by vertex index instead of through a vertex buffer.
The particle state never leaves the device after it has been seeded, so the buffer is shared between the two pipelines and ordered with buffer barriers rather than copied per frame.

### NeuralNetwork

This application evaluates a small multi-layer perceptron per pixel with cooperative vector instructions (`VK_NV_cooperative_vector`), using the `MLP.cpp` abstraction.
The network is a neural image field: it was trained to map a 2D coordinate to a colour, so running it over a fullscreen triangle reproduces the image it was fitted to, and the app can show it next to the original.
`MLP.cpp` reads the weights from file, converts them to the layout the hardware infers from, and describes the shape of the network to the shader through specialization constants, so the shader does not have to be changed when the network is.
Train a network with `python app/NeuralNetwork/train.py`, which needs PyTorch, NumPy and Pillow.
**(Requires a device with cooperative vector support.)**

### RayTracer

Mandrill abstracts some of the ray tracing handling as well (pipeline, shader binding table, and acceleration structure creation).
This ray tracer app shows how this functionality can be used.

### VolumeViewer

This application implements a path tracer for rendering of volumetric entities.
**(Requires OpenVDB, see below.)**

## OpenVDB

Mandrill supports the use of VDB files.
For this to work, OpenVDB has to be available on your system so that CMake can find it during project generation.
If it is not found, a warning message will be given and the use of `Texture3D` will not be available.
See `app/VolumeViewer` for an example of loading a volume from a VDB file and then rendering it with ray marching.

On Windows, the easiest way of setting up OpenVDB for Mandrill, is to use [vcpkg](https://github.com/microsoft/vcpkg):

	vcpkg install openvdb

If the `VCPKG_ROOT` environment variable points to your vcpkg installation, Mandrill uses the vcpkg toolchain automatically and OpenVDB is found.
To use another toolchain, pass `-DCMAKE_TOOLCHAIN_FILE=<path>` when configuring, and Mandrill will leave it as is.
The toolchain is only picked the first time a build folder is configured, so after installing vcpkg or OpenVDB, delete the CMake cache (or the build folder) and configure again.

When Mandrill is used as a submodule, the toolchain has to be chosen by your own project, since it must be set before your `project()` call.
Either pass `-DCMAKE_TOOLCHAIN_FILE=<path to vcpkg>/scripts/buildsystems/vcpkg.cmake` when configuring, or set it at the top of your `CMakeLists.txt`, before `project()`:

	if (NOT DEFINED CMAKE_TOOLCHAIN_FILE AND DEFINED ENV{VCPKG_ROOT})
	    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE FILEPATH "")
	endif()
