#include "PluginHelper.h"
#include "Lang.h"
#include "PluginHost.h"

using namespace juce;

namespace
{
    // Ein Preset braucht etwa eine Sekunde, das erste Laden eines großen Plugins auch einmal zwanzig
    constexpr int jobTimeoutMs = 60000, idleTimeoutMs = 45000, pingTimeoutMs = 15000;

    MemoryBlock pack (const var& v)
    {
        const auto s = JSON::toString (v, true);
        return { s.toRawUTF8(), s.getNumBytesAsUTF8() };
    }
    var unpack (const MemoryBlock& m) { return JSON::parse (m.toString()); }

    var object (std::initializer_list<std::pair<const char*, var>> fields)
    {
        auto* o = new DynamicObject();
        for (auto& [k, v] : fields)
            o->setProperty (k, v);
        return var (o);
    }
}

//==============================================================================
// Seite der App
class PluginHelper::Connection : public ChildProcessCoordinator
{
public:
    explicit Connection (PluginHelper& o) : owner (&o) {}
    ~Connection() override { killWorkerProcess(); }

    // Beide kommen von einem Hintergrund-Thread
    void handleMessageFromWorker (const MemoryBlock& m) override
    {
        MessageManager::callAsync ([o = owner, v = unpack (m)]
        {
            if (o != nullptr)
                o->finish ((int) v["id"], { (bool) v["ok"], v["error"].toString() });
        });
    }
    void handleConnectionLost() override
    {
        MessageManager::callAsync ([o = owner, self = this] { if (o != nullptr) o->helperLost (self); });
    }

private:
    const WeakReference<PluginHelper> owner;
};

String PluginHelper::describe (const String& e)
{
    if (e == "crashed")     return L ("Das Plugin ist abgestürzt", "The plugin crashed");
    if (e == "start")       return L ("Der Helfer zum Öffnen von Plugins startet nicht", "The helper that opens plugins does not start");
    if (e == "load")        return L ("Das Plugin lässt sich nicht laden", "The plugin cannot be loaded");
    if (e == "silent")      return L ("Das Preset gibt keinen Ton", "The preset makes no sound");
    if (e == "nowindow")    return L ("Dieses Plugin hat kein Fenster", "This plugin has no window");
    if (e == "emptywindow") return L ("Das Fenster des Plugins blieb leer", "The plugin window stayed empty");
    if (e == "mismatch")    return L ("Das Preset passt nicht zu diesem Plugin", "The preset does not fit this plugin");
    if (e == "damaged")     return L ("Das Preset ist beschädigt", "The preset is damaged");
    if (e == "unreadable")  return L ("Die Datei ist nicht lesbar", "The file cannot be read");
    if (e == "format")      return L ("Vorhören geht bei diesem Format nicht", "No preview for this format");
    if (e == "write")       return L ("Die Datei lässt sich nicht schreiben", "The file cannot be written");
    return e;
}

PluginHelper::PluginHelper() = default;
PluginHelper::~PluginHelper() { stopTimer(); }

void PluginHelper::render (const File& plugin, const File& preset, const String& area, const File& target, bool urgent, Callback done)
{
    auto job = std::make_unique<Job>();
    job->urgent = urgent;
    job->done = std::move (done);
    job->message = object ({ { "cmd", "render" }, { "plugin", plugin.getFullPathName() }, { "preset", preset.getFullPathName() },
                             { "area", area }, { "target", target.getFullPathName() } });
    add (std::move (job), urgent);
}

void PluginHelper::takePicture (const File& plugin, const File& target, Callback done)
{
    auto job = std::make_unique<Job>();
    job->urgent = true;
    job->done = std::move (done);
    job->message = object ({ { "cmd", "picture" }, { "plugin", plugin.getFullPathName() }, { "target", target.getFullPathName() } });
    add (std::move (job), true);
}

void PluginHelper::add (std::unique_ptr<Job> job, bool atFront)
{
    JUCE_ASSERT_MESSAGE_THREAD
    job->id = nextId++;
    if (atFront) waiting.push_front (std::move (job));
    else         waiting.push_back (std::move (job));
    startNext();
}

void PluginHelper::dropBackgroundJobs()
{
    waiting.erase (std::remove_if (waiting.begin(), waiting.end(), [] (auto& j) { return ! j->urgent; }), waiting.end());
}

void PluginHelper::startNext()
{
    if (current != nullptr || waiting.empty())
        return;

    if (connection == nullptr)
    {
        connection = std::make_unique<Connection> (*this);
        if (! connection->launchWorkerProcess (File::getSpecialLocation (File::currentExecutableFile), commandId, pingTimeoutMs, 0))
        {
            connection.reset();
            auto failed = std::move (waiting);
            waiting.clear();
            for (auto& j : failed)
                if (j->done) j->done ({ false, "start" });
            return;
        }
    }

    current = std::move (waiting.front());
    waiting.pop_front();
    current->message.getDynamicObject()->setProperty ("id", current->id);
    startedAt = Time::getMillisecondCounter();
    startTimer (500);
    if (! connection->sendMessageToWorker (pack (current->message)))
        helperLost (connection.get());
}

void PluginHelper::finish (int id, Result r)
{
    if (current == nullptr || current->id != id)
        return;    // Antwort auf einen Auftrag, der schon aufgegeben wurde
    const auto job = std::move (current);
    idleSince = Time::getMillisecondCounter();
    const WeakReference<PluginHelper> sp (this);
    if (job->done)
        job->done (r);
    if (sp != nullptr)
        startNext();
}

void PluginHelper::helperLost (const Connection* c)
{
    if (c != connection.get())
        return;
    connection.reset();
    if (current != nullptr)
        finish (current->id, { false, "crashed" });
    else
        startNext();
}

void PluginHelper::timerCallback()
{
    const auto now = Time::getMillisecondCounter();
    if (current != nullptr && now - startedAt > (uint32) jobTimeoutMs)
        helperLost (connection.get());                 // hängt: der Helfer beendet sich selbst (Wächter unten)
    else if (current == nullptr && waiting.empty() && now - idleSince > (uint32) idleTimeoutMs)
    {
        connection.reset();                            // nichts mehr zu tun: Plugin wieder aus dem Speicher
        stopTimer();
    }
}

//==============================================================================
// Seite des Helfers
namespace
{
    class HelperProcess : public ChildProcessWorker, private Thread
    {
    public:
        HelperProcess() : Thread ("Waechter") {}
        ~HelperProcess() override { stopThread (2000); }

        void start() { startThread(); }

        void handleMessageFromCoordinator (const MemoryBlock& m) override
        {
            busySince = Time::getMillisecondCounter();
            busy = true;
            MessageManager::callAsync ([this, v = unpack (m)] { run (v); });
        }

        void handleConnectionLost() override
        {
            lost = true;
            JUCEApplicationBase::quit();
        }

    private:
        void run (const var& v)
        {
            const auto id = (int) v["id"];
            const auto reply = [this, id] (const String& error)
            {
                busy = false;
                sendMessageToCoordinator (pack (object ({ { "id", id }, { "ok", error.isEmpty() }, { "error", error } })));
            };
            const File plugin (v["plugin"].toString()), target (v["target"].toString());
            if (v["cmd"].toString() == "picture")
                host.takePicture (plugin, target, reply);
            else
                host.render (plugin, File (v["preset"].toString()), v["area"].toString(), target, reply);
        }

        /** Beendet den Prozess hart, wenn ein Plugin hängt oder die App weg ist und das Aufräumen nicht vorankommt. */
        void run() override
        {
            int lostFor = 0;
            while (! threadShouldExit())
            {
                wait (500);
                if (lost && ++lostFor > 10)
                    Process::terminate();
                if (busy && Time::getMillisecondCounter() - busySince.load() > (uint32) jobTimeoutMs + 2000)
                    Process::terminate();
            }
        }

        PluginHost host;
        std::atomic<bool> busy { false }, lost { false };
        std::atomic<uint32> busySince { 0 };
    };

    std::unique_ptr<HelperProcess> helper;
}

bool PluginHelper::runAsHelper (const String& commandLine)
{
    if (! isHelperCommandLine (commandLine))
        return false;

   #if JUCE_MAC
    Process::setDockIconVisible (false);
   #endif
    helper = std::make_unique<HelperProcess>();
    if (helper->initialiseFromCommandLine (commandLine, commandId, pingTimeoutMs))
        helper->start();
    else
        JUCEApplicationBase::quit();
    return true;
}

void PluginHelper::shutdownHelper()
{
    helper.reset();
}
