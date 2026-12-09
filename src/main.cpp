/**
 * @file main.cpp
 * @brief The program: window, renderer, settings, input, audio, assets, the scene, and the game loop.
 *
 * Command line:
 * - `--scene <path>`: the scene to open at startup (relative to assets/), instead of HephaestianSettings' startupScene.
 * - `--screenshot-and-exit <seconds> <file.bmp>`: render for that long, save one frame, log the frame statistics and
 *   quit (automated checks).
 */
#include <Vulkanised/Logger.h>
#include <Vulkanised/VulkanRenderer.h>

#include "Hephaestian/Assets/AssetLibrary.h"
#include "Hephaestian/Core/AssetPaths.h"
#include "Hephaestian/Input/InputActionTable.h"
#include "Hephaestian/Input/InputManager.h"
#include "Hephaestian/Input/PlayerInputCommandBuilder.h"
#include "Hephaestian/ECS/ComponentDescription.h"
#include "Hephaestian/ECS/EngineComponentDescriptions.h"
#include "Hephaestian/ECS/Scene.h"
#include "Hephaestian/Scripting/ScriptModule.h"
#include "Hephaestian/Scripting/ScriptRuntime.h"
#include "Hephaestian/Settings/HephaestianSettingsManager.h"
#include "Hephaestian/UI/EntityInspectorWidget.h"
#include "Hephaestian/UI/HephaestianSettingsWidget.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include <imgui.h>

/// Little trick I stole from Rust. Ideally this should be immutable and thread-safe, but at least it is supposed to be somehow thread-safe now. This might come in handy down the line.
Vulkanised::VAtomic<GLFWwindow> window;
Vulkanised::VulkanRenderer renderer;	///< The one renderer

/**
 * @brief Starts GLFW and opens the game window (no OpenGL context: Vulkan draws into it), with Hephaestian's icon.
 *
 * On Windows the icon is compiled into the exe (resources/Hephaestian.rc) and GLFW applies it itself; elsewhere it's
 * loaded from assets/resources/Hephaestos.png. Throws if GLFW or the window can't be created.
 * @param wName The window's title.
 * @param width Its width, in screen pixels.
 * @param height Its height, in screen pixels.
 */
static void initWindow(std::string_view wName = "Test Window", const int width = 800, const int height = 600)
{
	if (glfwInit() == GLFW_FALSE)
	{
		constexpr const char* message{ "Failed to initialize GLFW" };
		LOGE(message);
		throw std::runtime_error(message);
	}

	// Set GLFW to not create an OpenGL context
	glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

	// Create the raw pointer
	GLFWwindow* rawWindow = glfwCreateWindow(width, height, wName.data(), nullptr, nullptr);

	if (!rawWindow)
	{
		LOGNTHROW("Failed to create GLFW window");
	}

	// Sets Hephaestian's icon, courtesy of Martin's Legion. Found next to the exe, wherever it's launched from.
	// Not on Windows: there the icon is compiled into the exe (resources/Hephaestian.rc) and GLFW applies it on its own,
	// with a properly drawn image for every size instead of this single 500px one scaled down.
#if !defined(_WIN32)
	const std::string WindowIconFilePath = (Vulkanised::Utilities::File::getRuntimeAssetsDirectory() / "resources" / "Hephaestos.png").string();
	GLFWimage icon{};
	icon.pixels = stbi_load(WindowIconFilePath.c_str(), &icon.width, &icon.height, nullptr, 4);
	if (icon.pixels)
	{
		if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND)
			glfwSetWindowIcon(rawWindow, 1, &icon);
		stbi_image_free(icon.pixels);
	}
	else
	{
		LOGE("Failed to use Hephaestian's icon.");
	}
#endif

	// Wrap it in a shared_ptr with a custom deleter
	// We pass glfwDestroyWindow as the function to call when the ref count hits 0
	window = std::shared_ptr<GLFWwindow>(rawWindow, glfwDestroyWindow);
}

/**
 * @brief Sets everything up, runs the game loop until the window closes, then shuts down.
 *
 * Each frame: input and settings hot reload, the ImGui settings window, application keys (mouse capture, F12
 * screenshots), the simulation, audio, then the environment and rendering.
 * @param ArgumentCount How many command line arguments there are (see the file description).
 * @param Arguments The command line arguments.
 * @return EXIT_SUCCESS, or EXIT_FAILURE if the renderer couldn't start.
 */
auto main(int ArgumentCount, char** Arguments) -> int
{
	using namespace Hephaestian;

	// Command line:
	//	"--scene <path>": the scene to open at startup (relative to assets/), instead of HephaestianSettings' startupScene
	//	"--screenshot-and-exit <seconds> <file.bmp>": render for that long, save one frame, quit (automated checks)
	std::optional<std::filesystem::path> StartupSceneFromCommandLine;
	std::optional<float> ScreenshotAndExitAfterSeconds;
	std::filesystem::path ScreenshotAndExitFilePath;
	for (int CurrentArgumentIndex{ 1 }; CurrentArgumentIndex < ArgumentCount; ++CurrentArgumentIndex)
	{
		const std::string_view CurrentArgument{ Arguments[CurrentArgumentIndex] };
		if (CurrentArgument == "--scene" && CurrentArgumentIndex + 1 < ArgumentCount)
		{
			StartupSceneFromCommandLine = Arguments[CurrentArgumentIndex + 1];
		}
		else if (CurrentArgument == "--screenshot-and-exit" && CurrentArgumentIndex + 2 < ArgumentCount)
		{
			ScreenshotAndExitAfterSeconds = std::stof(Arguments[CurrentArgumentIndex + 1]);
			ScreenshotAndExitFilePath = Arguments[CurrentArgumentIndex + 2];
		}
	}

	LOGH("Hephaestian lives");

	// Create window
	initWindow("Hephaestian", 1366, 768);

	// Create Vulkan renderer instance and initialize it with the window
	if (renderer.init(window.load().get()) == EXIT_FAILURE)
	{
		printf("Failed to initialize Vulkan renderer\n");
		return EXIT_FAILURE;
	}

	// Engine settings (HephaestianSettings.json, next to the exe; the repository's in Debug builds). Everything that
	// depends on a setting subscribes to it, so it follows along no matter who changes it: a GUI, a key press, or someone
	// editing the JSON while the game runs.
	// (Clear colour and light are applied every frame instead, since the loaded scene can override them.)
	HephaestianSettingsManager SettingsManager;
	const SettingsChangeSubscription RendererSettingsSubscription = SettingsManager.subscribeToSettingsChanges(
		[](const HephaestianSettings& NewSettings, const HephaestianSettings& PreviousSettings)
		{
			renderer.setInfiniteGridVisible(NewSettings.m_ShowInfiniteGrid);	// Also runs once right now, applying the loaded values
			renderer.setVerticalSyncEnabled(NewSettings.m_IsVerticalSyncEnabled);	// Rebuilds the swapchain on the next frame if it changed
			if (NewSettings.m_IsVerticalSyncEnabled != PreviousSettings.m_IsVerticalSyncEnabled)
			{
				LOG("Vertical sync {}", NewSettings.m_IsVerticalSyncEnabled ? "on" : "off");
			}
			if (NewSettings.m_ShowInfiniteGrid != PreviousSettings.m_ShowInfiniteGrid)
			{
				LOG("Infinite grid {}", NewSettings.m_ShowInfiniteGrid ? "shown" : "hidden");
			}
		});

	InputManager Input;
	Input.attachToWindow(window.load().get());

	// ImGui AFTER the InputManager: it chains onto the GLFW callbacks that are already installed, so both keep getting input
	renderer.initialiseImGui(window.load().get());

	// --- AUDIO --- (declared before the asset library and the scene, so it outlives every sound and source using it)
	// Started with the saved HRTF choice, so the output isn't rebuilt on the first frame (an unknown name is warned about by the scene)
	Audio::AudioEngine GameAudioEngine(Audio::parseHrtfModeName(SettingsManager.getCurrentSettings().m_AudioHrtfMode).value_or(Audio::HrtfMode::Automatic));

	// --- SCENE ---
	// Every model, texture, primitive, sprite sheet and sound is loaded once and shared by whichever scenes use it
	Assets::AssetLibrary AssetLibrary(renderer, GameAudioEngine);

	// What every component looks like as data (the inspector now, scene files, the network and scripts later)
	ComponentDescriptionRegistry ComponentDescriptions;
	registerEngineComponentDescriptions(ComponentDescriptions);

	Scene GameScene;
	GameScene.setAudioEngine(GameAudioEngine);
	GameScene.setComponentDescriptions(ComponentDescriptions);
	// Debug builds read it from the repository's assets folder (Core/AssetPaths.h), so edits there need no rebuild
	const std::filesystem::path StartupSceneFilePath = getGameAssetsDirectory()
		/ StartupSceneFromCommandLine.value_or(SettingsManager.getCurrentSettings().m_StartupSceneRelativePath);
	if (!GameScene.loadFromJsonFile(StartupSceneFilePath, AssetLibrary))
	{
		LOGE("The startup scene couldn't be loaded: pick one in the settings window.");
	}

	// The game's input actions, from a file rather than engine code. Every machine loads the same file, so an action's
	// bit in a command means the same thing everywhere.
	InputActionTable InputActions;
	InputActions.loadFromJsonFile(resolveAssetPath("InputActions.json"));
	GameScene.setInputActionTable(InputActions);

	// This machine's player: keys -> actions -> one command per tick (bindings live here, not on the entities)
	PlayerInputCommandBuilder LocalPlayerInputCommandBuilder(InputActions);
	// Key bindings follow the settings: startup, the settings window, or the JSON edited while the game runs
	const SettingsChangeSubscription KeyBindingsSubscription = SettingsManager.subscribeToSettingsChanges(
		[&LocalPlayerInputCommandBuilder](const HephaestianSettings& NewSettings, const HephaestianSettings&)
		{
			LocalPlayerInputCommandBuilder.applyKeyBindingOverrides(NewSettings.m_KeyBindingsByActionName);	// Also runs once right now
		});

	UI::HephaestianSettingsWidget SettingsWidget(SettingsManager, GameScene, AssetLibrary, renderer, Input, LocalPlayerInputCommandBuilder);

	UI::EntityInspectorWidget EntityInspector(GameScene, ComponentDescriptions);

	// --- SCRIPTING ---
	// The WebAssembly runtime every script runs in: created before any script, destroyed after the last one
	Scripting::ScriptRuntime GameScriptRuntime;

	// TEMPORARY (Step D test, replaced by script components in Step E): one script, its onStart once, its onTick every tick.
	// Debug builds read it from the repository (Core/AssetPaths.h), so rebuilding it there hot reloads it.
	Scripting::ScriptModule HelloScript(GameScriptRuntime, resolveAssetPath("Scripts/hello_rust.wasm"));
	if (HelloScript.load())
	{
		HelloScript.callExport("onStart");
	}
	// Scripts are checked for changes twice a second, not every frame (it asks the file system)
	constexpr double c_ScriptReloadCheckIntervalInSeconds{ 0.5 };
	double NextScriptReloadCheckTimeInSeconds{ 0.0 };

	LOGH("Controls: left click to capture the mouse, Escape to release it, F12 for a screenshot. Movement keys are under Key bindings in the settings window.");

	double LastFrameTimeInSeconds{ glfwGetTime() };
	double SimulationTimeAccumulatorInSeconds{ 0.0 };

	// The longest a frame is allowed to count as: a breakpoint, a window drag or a resize doesn't cause a huge catch-up.
	// It also sets how many ticks one frame may run (see MaximumSimulationTicksThisFrame), so the cap scales with the tick rate.
	constexpr double c_MaximumFrameDurationInSeconds{ 0.1 };

	// --- GAME LOOP ---
	while (!glfwWindowShouldClose(window.load().get()))
	{
		Input.beginNewFrame();
		glfwPollEvents();
		SettingsManager.pollSettingsFileForExternalChanges();	// Picks up edits to HephaestianSettings.json (checks twice a second at most)

		const double CurrentFrameTimeInSeconds = glfwGetTime();
		// Clamped so a breakpoint, a window drag or a resize doesn't teleport everything on the next frame
		const double FrameDurationInSeconds = std::min(CurrentFrameTimeInSeconds - LastFrameTimeInSeconds, c_MaximumFrameDurationInSeconds);
		SimulationTimeAccumulatorInSeconds += FrameDurationInSeconds;
		// Read every frame, so changing the tick rate in the settings (or the JSON) applies immediately
		const double SimulationTickDurationInSeconds = SettingsManager.getCurrentSettings().getSimulationTickDurationInSeconds();
		LastFrameTimeInSeconds = CurrentFrameTimeInSeconds;


		// TEMPORARY (Step D): hot reload. A reloaded script starts over, so it gets its onStart again.
		if (CurrentFrameTimeInSeconds >= NextScriptReloadCheckTimeInSeconds)
		{
			NextScriptReloadCheckTimeInSeconds = CurrentFrameTimeInSeconds + c_ScriptReloadCheckIntervalInSeconds;
			if (HelloScript.reloadIfFileChanged())
			{
				HelloScript.callExport("onStart");
			}
		}

		// 1. UI (built first, so ImGui already knows this frame whether the mouse is over one of its windows)
		renderer.beginImGuiFrame();
		SettingsWidget.drawSettingsWindow();
		EntityInspector.drawInspectorWindow();

		// 2. APPLICATION-LEVEL INPUT
		ImGuiIO& ImGuiInputOutput = ImGui::GetIO();
		if (Input.wasMouseButtonPressedThisFrame(GLFW_MOUSE_BUTTON_LEFT) && !ImGuiInputOutput.WantCaptureMouse)
		{
			Input.setMouseCursorCaptured(true);	// Clicking the 3D view grabs the mouse, clicking the settings window doesn't
		}
		if (Input.wasKeyPressedThisFrame(GLFW_KEY_ESCAPE))
		{
			Input.setMouseCursorCaptured(false);
		}
		if (Input.wasKeyPressedThisFrame(GLFW_KEY_F12))
		{
			const auto ScreenshotTimestampInSeconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
			renderer.requestScreenshot(Vulkanised::Utilities::File::getExecutableDirectory() / "Screenshots" / ("Hephaestian_" + std::to_string(ScreenshotTimestampInSeconds) + ".bmp"));
		}
		if (ScreenshotAndExitAfterSeconds.has_value() && CurrentFrameTimeInSeconds >= ScreenshotAndExitAfterSeconds.value())
		{
			if (!renderer.isScreenshotPending() && !ScreenshotAndExitFilePath.empty())
			{
				renderer.requestScreenshot(ScreenshotAndExitFilePath);	// Saved by this frame's SubmitFrame
				ScreenshotAndExitFilePath.clear();
			}
			else if (!renderer.isScreenshotPending())
			{
				glfwSetWindowShouldClose(window.load().get(), GLFW_TRUE);	// The screenshot frame has been submitted: done

				// Automated runs read their performance numbers from here
				const Vulkanised::Rendering::FrameStatistics& Statistics = renderer.getFrameStatistics();
				LOG("Frame statistics: frame {:.3f} ms, CPU submit {:.3f} ms, CPU waiting on GPU {:.3f} ms, GPU {:.3f} ms, instances {} submitted / {} culled / {} drawn, {} draw calls",
					Statistics.m_FrameIntervalInMilliseconds, Statistics.m_CpuSubmitTimeInMilliseconds, Statistics.m_CpuWaitForGpuTimeInMilliseconds, Statistics.m_GpuFrameTimeInMilliseconds,
					Statistics.m_SubmittedInstanceCount, Statistics.m_CulledInstanceCount, Statistics.m_DrawnInstanceCount, Statistics.m_DrawCallCount);
			}
		}
		// While looking around, the (hidden, locked) cursor must not hover or click ImGui windows behind our back
		if (Input.isMouseCursorCaptured())
		{
			ImGuiInputOutput.ConfigFlags |= ImGuiConfigFlags_NoMouse;
		}
		else
		{
			ImGuiInputOutput.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
		}

		// TEMPORARY (one-shot test, to be removed once checked): U plays ugotthat.mp3 as a one-shot, not tied to any entity
		if (Input.wasKeyPressedThisFrame(GLFW_KEY_U) && !ImGuiInputOutput.WantCaptureKeyboard)
		{
			if (const std::shared_ptr<const Audio::SoundAsset> OneShotTestSound = AssetLibrary.getOrLoadSound("Audio/ugotthat.mp3"))
			{
				GameAudioEngine.playOneShot(OneShotTestSound, {});
			}
		}

		// 3. SIMULATION: zero or more fixed ticks, each driven by one command; then PRESENTATION: per frame
		// While an ImGui text field has the keyboard, typing doesn't fly the camera around
		LocalPlayerInputCommandBuilder.collectFrameInput(Input, ImGuiInputOutput.WantCaptureKeyboard || SettingsWidget.isWaitingForKeyToBind());

		// Enough ticks to catch up on the longest frame we allow, whatever the tick rate (6 at 60 Hz, 24 at 240 Hz). Only a
		// frame longer than that (when ticks themselves are too slow) drops the backlog: protection against the spiral of death.
		const int MaximumSimulationTicksThisFrame = static_cast<int>(std::ceil(c_MaximumFrameDurationInSeconds / SimulationTickDurationInSeconds));

		int SimulationTicksThisFrame{ 0 };
		while (SimulationTimeAccumulatorInSeconds >= SimulationTickDurationInSeconds && SimulationTicksThisFrame < MaximumSimulationTicksThisFrame)
		{
			const PlayerInputCommand LocalPlayerCommand = LocalPlayerInputCommandBuilder.buildCommandForTick(GameScene.getCurrentSimulationTickNumber() + 1);
			GameScene.runSimulationTick(LocalPlayerCommand, SettingsManager.getCurrentSettings(), static_cast<float>(SimulationTickDurationInSeconds));
			HelloScript.callExport("onTick");	// TEMPORARY (Step D)
			SimulationTimeAccumulatorInSeconds -= SimulationTickDurationInSeconds;
			++SimulationTicksThisFrame;
		}
		if (SimulationTicksThisFrame == MaximumSimulationTicksThisFrame)
		{
			SimulationTimeAccumulatorInSeconds = std::min(SimulationTimeAccumulatorInSeconds, SimulationTickDurationInSeconds);	// Too far behind: drop the backlog (slow motion beats freezing)
		}

		// What's left in the accumulator is how far we are towards the next tick: draw that far between the last two
		const float InterpolationFactor = static_cast<float>(SimulationTimeAccumulatorInSeconds / SimulationTickDurationInSeconds);
		GameScene.updatePresentation(static_cast<float>(FrameDurationInSeconds), InterpolationFactor);

		// 3b. AUDIO: sources follow their entities, the listener its entity or the camera. "Active" = focused and not minimised.
		GLFWwindow* const RawWindow = window.load().get();
		const bool IsWindowActive = glfwGetWindowAttrib(RawWindow, GLFW_FOCUSED) == GLFW_TRUE && glfwGetWindowAttrib(RawWindow, GLFW_ICONIFIED) == GLFW_FALSE;
		GameScene.updateAudio(SettingsManager.getCurrentSettings(), IsWindowActive);

		// 4. ENVIRONMENT (the scene's clear colour/light where it sets them, the engine settings otherwise), then
		//    BUILD RENDER PACKET + SUBMIT TO RENDERER (active camera, then one instance per submesh of every model, then the UI on top)
		GameScene.applyEnvironmentToRenderer(renderer, SettingsManager.getCurrentSettings());
		GameScene.renderToRenderer(renderer);
	}

	// GLFW gets terminated by the renderer's cleanup, so let go of the window's callbacks before that
	Input.detachFromWindow();
	renderer.cleanup();

	return EXIT_SUCCESS;
}
