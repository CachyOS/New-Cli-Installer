#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>

#if QT_CONFIG(vulkan)
#include <QVulkanFunctions>
#include <QVulkanInstance>
#endif

#include "cachyos/logging.hpp"

#include <algorithm>  // for any_of

#include <spdlog/spdlog.h>  // for info

namespace {

// Qt Quick has no fallback once an API is forced, so only pick Vulkan when a
// real (non-software) GPU is enumerable; llvmpipe/lavapipe stay on the default.
bool has_vulkan_gpu() {
#if QT_CONFIG(vulkan)
    QVulkanInstance instance;
    if (!instance.create()) {
        return false;
    }
    auto* functions = instance.functions();
    uint32_t count  = 0;
    if (functions->vkEnumeratePhysicalDevices(instance.vkInstance(), &count, nullptr) != VK_SUCCESS || count == 0) {
        return false;
    }
    QList<VkPhysicalDevice> devices(count);
    functions->vkEnumeratePhysicalDevices(instance.vkInstance(), &count, devices.data());
    return std::ranges::any_of(devices, [functions](VkPhysicalDevice device) {
        VkPhysicalDeviceProperties properties{};
        functions->vkGetPhysicalDeviceProperties(device, &properties);
        return properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU;
    });
#else
    return false;
#endif
}

}  // namespace

int main(int argc, char* argv[]) {
    // Make gucc log every command it runs ([exec]/[exec_follow] cmd lines), so
    // the GUI matches the headless CLI's verbosity. pkexec strips the launching
    // shell's environment, so we can't rely on the live ISO exporting this.
    qputenv("LOG_EXEC_CMDS", "1");

    // shared logger for installer backend
    spdlog::set_default_logger(cachyos::installer::logging::init());
    cachyos::installer::logging::attach_stdout_sink();

    spdlog::info("CachyOS Installer GUI starting...");

    QGuiApplication app(argc, argv);
    app.setApplicationName("CachyOS Installer");
    app.setOrganizationName("CachyOS");

    // Basic: no Material/Fusion dependency, and it is what noctalia styles over.
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    // An explicit QSG_RHI_BACKEND always wins.
    if (!qEnvironmentVariableIsSet("QSG_RHI_BACKEND") && has_vulkan_gpu()) {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    }

    QQmlApplicationEngine engine;

    const QUrl url(QStringLiteral("qrc:/qt/qml/CachyInstaller/qml/main.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);
    engine.load(url);

    return QGuiApplication::exec();
}
