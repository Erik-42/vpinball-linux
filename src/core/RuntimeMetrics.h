// license:GPLv3+

#pragma once

#include "utils/JsonWriter.h"
#include "utils/Logger.h"
#include "utils/wintimer.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// Runtime metrics of a play session, dumped as JSON with '-DumpMetrics <file>'.
//
// The recorder is a singleton filled by the player loop (one sample per rendered frame plus
// events like table load or quit). Writing happens once, when the session ends, so a run
// started with '-Play table.vpx -RunFrames 600 -DumpMetrics metrics.json' produces a complete
// document without instrumenting the table script.
class RuntimeMetrics final
{
public:
   struct FrameSample
   {
      int frame = 0;
      unsigned int frameUs = 0;
      unsigned int physicsUs = 0;
      unsigned int scriptUs = 0;
      unsigned int sleepUs = 0;
      unsigned int prepareUs = 0;
      unsigned int renderSubmitUs = 0;
      unsigned int renderFlipUs = 0;
   };

   struct TimelineEvent
   {
      double timeMs = 0;
      std::string name;
      std::string detail;
   };

   static RuntimeMetrics &Instance()
   {
      static RuntimeMetrics instance;
      return instance;
   }

   // Empty path disables the recorder
   void SetOutputPath(const std::filesystem::path &path)
   {
      m_path = path;
      m_samples.clear();
      m_events.clear();
      m_started = false;
   }
   bool IsEnabled() const { return !m_path.empty(); }

   void Start(const std::string &tablePath)
   {
      if (!IsEnabled())
         return;
      m_tablePath = tablePath;
      m_start = std::chrono::steady_clock::now();
      m_samples.clear();
      m_events.clear();
      m_started = true;
   }

   // One sample per rendered frame, taken from the frame profiler (microseconds)
   void Sample(const int frame, const FrameProfiler &profiler)
   {
      if (!IsEnabled() || !m_started || m_samples.size() >= MAX_SAMPLES)
         return;
      FrameSample sample;
      sample.frame = frame;
      sample.frameUs = profiler.GetPrev(FrameProfiler::PROFILE_FRAME);
      sample.physicsUs = profiler.GetPrev(FrameProfiler::PROFILE_PHYSICS);
      sample.scriptUs = profiler.GetPrev(FrameProfiler::PROFILE_SCRIPT);
      sample.sleepUs = profiler.GetPrev(FrameProfiler::PROFILE_SLEEP);
      sample.prepareUs = profiler.GetPrev(FrameProfiler::PROFILE_PREPARE_FRAME);
      sample.renderSubmitUs = profiler.GetPrev(FrameProfiler::PROFILE_RENDER_SUBMIT);
      sample.renderFlipUs = profiler.GetPrev(FrameProfiler::PROFILE_RENDER_FLIP);
      m_samples.push_back(sample);
   }

   void Event(const std::string &name, const std::string &detail = {})
   {
      if (!IsEnabled() || !m_started)
         return;
      m_events.push_back({ ElapsedMs(), name, detail });
   }

   double ElapsedMs() const
   {
      return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count();
   }

   // Write the document and stop the recording. Returns the path written (empty when disabled).
   std::filesystem::path Flush()
   {
      if (!IsEnabled() || !m_started)
         return {};
      m_started = false;
      const double elapsedMs = ElapsedMs();

      // Averages over the samples, to avoid recomputing them in every consumer
      double totalFrameUs = 0., totalPhysicsUs = 0., totalScriptUs = 0., totalPrepareUs = 0.;
      double totalRenderUs = 0., totalSleepUs = 0.;
      unsigned int minFrameUs = 0, maxFrameUs = 0;
      for (const FrameSample &sample : m_samples)
      {
         totalFrameUs += sample.frameUs;
         totalPhysicsUs += sample.physicsUs;
         totalScriptUs += sample.scriptUs;
         totalPrepareUs += sample.prepareUs;
         totalRenderUs += sample.renderSubmitUs + sample.renderFlipUs;
         totalSleepUs += sample.sleepUs;
         if (minFrameUs == 0 || sample.frameUs < minFrameUs)
            minFrameUs = sample.frameUs;
         if (sample.frameUs > maxFrameUs)
            maxFrameUs = sample.frameUs;
      }
      const double count = static_cast<double>(m_samples.size());

      VPX::Json::Writer json;
      json.BeginObject();
      json.Key("tool").Value("vpinball");
      json.Key("table").Value(m_tablePath);
      json.Key("durationMs").Value(elapsedMs, 1);
      json.Key("frames").Value(static_cast<size_t>(m_samples.size()));
      if (count > 0.)
         json.Key("fps").Value(1000. * count / std::max(elapsedMs, 1.), 2);
      json.Key("samples").BeginArray();
      for (const FrameSample &sample : m_samples)
      {
         json.BeginObject();
         json.Key("frame").Value(sample.frame);
         json.Key("frame_us").Value(sample.frameUs);
         json.Key("physics_us").Value(sample.physicsUs);
         json.Key("script_us").Value(sample.scriptUs);
         json.Key("prepare_us").Value(sample.prepareUs);
         json.Key("render_us").Value(sample.renderSubmitUs + sample.renderFlipUs);
         json.Key("sleep_us").Value(sample.sleepUs);
         json.EndObject();
      }
      json.EndArray();
      json.Key("summary").BeginObject();
      json.Key("frameUs").BeginObject();
      json.Key("avg").Value(count > 0. ? totalFrameUs / count : 0., 1);
      json.Key("min").Value(minFrameUs);
      json.Key("max").Value(maxFrameUs);
      json.EndObject();
      json.Key("physicsUs").Value(count > 0. ? totalPhysicsUs / count : 0., 1);
      json.Key("scriptUs").Value(count > 0. ? totalScriptUs / count : 0., 1);
      json.Key("prepareUs").Value(count > 0. ? totalPrepareUs / count : 0., 1);
      json.Key("renderUs").Value(count > 0. ? totalRenderUs / count : 0., 1);
      json.Key("sleepUs").Value(count > 0. ? totalSleepUs / count : 0., 1);
      json.EndObject();
      json.Key("events").BeginArray();
      for (const TimelineEvent &event : m_events)
      {
         json.BeginObject();
         json.Key("t_ms").Value(event.timeMs, 1);
         json.Key("name").Value(event.name);
         if (!event.detail.empty())
            json.Key("detail").Value(event.detail);
         json.EndObject();
      }
      json.EndArray();
      json.EndObject();

      std::error_code ec;
      if (const std::filesystem::path parent = m_path.parent_path(); !parent.empty())
         std::filesystem::create_directories(parent, ec);
      std::ofstream output(m_path, std::ios::binary | std::ios::trunc);
      if (!output)
      {
         PLOGE << "Unable to write the metrics file: " << m_path.string();
         return {};
      }
      const std::string &document = json.Str();
      output.write(document.data(), static_cast<std::streamsize>(document.size()));
      output.close();
      PLOGI << "Metrics written to " << m_path.string() << " (" << m_samples.size() << " frames)";
      m_samples.clear();
      m_events.clear();
      return m_path;
   }

private:
   RuntimeMetrics() = default;

   std::filesystem::path m_path;
   std::string m_tablePath;
   std::chrono::steady_clock::time_point m_start;
   std::vector<FrameSample> m_samples;
   std::vector<TimelineEvent> m_events;
   bool m_started = false;
   static constexpr size_t MAX_SAMPLES = 200000; // ~1h at 60fps, bounds the memory footprint
};
