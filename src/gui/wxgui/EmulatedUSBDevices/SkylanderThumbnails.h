#pragma once

#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <wx/bitmap.h>
#include <wx/event.h>
#include <wx/image.h>

// Provides downscaled versions of the optional, user-supplied figure images
// All disk access, decoding and scaling happens on a worker thread. Every image is only read from disk once, afterwards it is kept in memory
// Figures are identified by (id << 16 | variant)
class SkylanderThumbnails : public wxEvtHandler
{
  public:
	struct Thumbnail
	{
		wxBitmap bitmap; // invalid if there is no usable image for the figure
		int size;		 // the size which was requested, in physical pixels
	};

	// onChanged is called on the UI thread with the ids of the figures whose thumbnail has changed
	// An empty list means that all of them may have changed
	SkylanderThumbnails(int maxSize, std::function<void(const std::vector<uint32>&)> onChanged);
	~SkylanderThumbnails();

	// Looks for image files in the background. Loaded images are only dropped if files have changed
	void Scan(const fs::path& directory);

	// The size of the square which the images are fitted into, in physical pixels
	void SetSize(int size);

	// Returns nullptr while the image is still loading, in which case onChanged is called later
	// After changing the size, the thumbnail of the previous size is returned in the meantime
	const Thumbnail* Get(uint32 ids);

	// Turns a figure name such as "Eruptor (LightCore)" into "eruptor_lightcore"
	static std::string NormalizeName(const std::string& name);

  private:
	struct ImageFile
	{
		fs::path path;
		fs::file_time_type modified;

		bool operator==(const ImageFile&) const = default;
	};
	// maps normalized file names without extension to files
	using FileIndex = std::map<std::string, ImageFile>;

	struct LoadedImage
	{
		uint32 ids;
		int size;
		std::unique_ptr<wxImage> image; // nullptr if there is no usable image for the figure
	};

	static FileIndex BuildIndex(const fs::path& directory);
	static const ImageFile* FindImage(const FileIndex& index, uint32 ids);
	static std::unique_ptr<wxImage> LoadSource(const ImageFile& file, int maxSize);
	static std::unique_ptr<wxImage> FitImage(const wxImage& image, int size);

	void WorkerThread();
	void OnWorkerResults();

	const int m_maxSize;
	const std::function<void(const std::vector<uint32>&)> m_onChanged;

	// only used by the UI thread
	std::unordered_map<uint32, Thumbnail> m_thumbnails;
	std::unordered_set<uint32> m_requested;
	int m_size;

	// shared with the worker thread and protected by m_mutex
	std::mutex m_mutex;
	std::condition_variable m_condition;
	bool m_stop = false;
	std::optional<fs::path> m_scanRequest;
	std::vector<uint32> m_loadRequests; // the most recent request is handled first
	int m_requestedSize;
	std::vector<LoadedImage> m_results;
	bool m_resultsInvalidated = false; // set if the files have changed, so everything loaded before m_results is outdated
	bool m_notificationPending = false;

	std::thread m_worker;
};
