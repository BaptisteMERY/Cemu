#include "SkylanderThumbnails.h"

#include "Cafe/OS/libs/nsyshid/SkylanderData.h"
#include "Common/FileStream.h"
#include "util/helpers/helpers.h"

#include <wx/log.h>
#include <wx/mstream.h>

#ifdef __WXGTK__
#include <glib.h>
#endif

SkylanderThumbnails::SkylanderThumbnails(int maxSize, std::function<void(const std::vector<uint32>&)> onChanged)
	: m_maxSize(maxSize), m_onChanged(std::move(onChanged)), m_size(maxSize), m_requestedSize(maxSize)
{
	m_worker = std::thread(&SkylanderThumbnails::WorkerThread, this);
}

SkylanderThumbnails::~SkylanderThumbnails()
{
	{
		std::lock_guard lock(m_mutex);
		m_stop = true;
	}
	m_condition.notify_one();
	m_worker.join();
}

void SkylanderThumbnails::Scan(const fs::path& directory)
{
	{
		std::lock_guard lock(m_mutex);
		m_scanRequest = directory;
	}
	m_condition.notify_one();
}

void SkylanderThumbnails::SetSize(int size)
{
	m_size = std::min(size, m_maxSize);
	std::lock_guard lock(m_mutex);
	m_requestedSize = m_size;
}

const SkylanderThumbnails::Thumbnail* SkylanderThumbnails::Get(uint32 ids)
{
	const auto it = m_thumbnails.find(ids);
	const Thumbnail* thumbnail = it != m_thumbnails.end() ? &it->second : nullptr;
	// missing images don't depend on the size
	const bool isUpToDate = thumbnail && (!thumbnail->bitmap.IsOk() || thumbnail->size == m_size);
	if (!isUpToDate && m_requested.insert(ids).second)
	{
		{
			std::lock_guard lock(m_mutex);
			m_loadRequests.emplace_back(ids);
		}
		m_condition.notify_one();
	}
	return thumbnail;
}

// This has to match the naming rule of the Dolphin version of the figure gallery, so that the same image files can be used for both
std::string SkylanderThumbnails::NormalizeName(const std::string& name)
{
	std::string result;
	const auto addCharacter = [&result](uint32 c) {
		if (c >= 'A' && c <= 'Z')
			c += 'a' - 'A';
		if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
			result.push_back((char)c);
		else if (c == '\'' || c == 0x2019) // straight and typographic apostrophe
			return;
		else if (!result.empty() && result.back() != '_')
			result.push_back('_');
	};

#ifdef __WXGTK__
	// split characters with accents into the base character and combining marks, then ignore the marks
	if (gchar* decomposed = g_utf8_normalize(name.data(), (gssize)name.size(), G_NORMALIZE_ALL))
	{
		for (const gchar* c = decomposed; *c; c = g_utf8_next_char(c))
		{
			const gunichar character = g_utf8_get_char(c);
			if (!g_unichar_ismark(character))
				addCharacter(character);
		}
		g_free(decomposed);
	}
#else
	for (const wxUniChar c : wxString::FromUTF8(name))
		addCharacter(c.GetValue());
#endif

	if (!result.empty() && result.back() == '_')
		result.pop_back();
	return result;
}

SkylanderThumbnails::FileIndex SkylanderThumbnails::BuildIndex(const fs::path& directory)
{
	std::vector<fs::path> paths;
	std::error_code ec;
	// subdirectories are intentionally ignored
	for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec))
	{
		std::error_code fileEc;
		if (!it->is_regular_file(fileEc))
			continue;
		const std::string extension = boost::to_lower_copy(_pathToUtf8(it->path().extension()));
		if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".webp" || extension == ".bmp" || extension == ".gif")
			paths.emplace_back(it->path());
	}
	std::sort(paths.begin(), paths.end());

	FileIndex index;
	for (const auto& path : paths)
	{
		std::error_code fileEc;
		index.try_emplace(NormalizeName(_pathToUtf8(path.stem())), ImageFile{path, fs::last_write_time(path, fileEc)});
	}
	return index;
}

const SkylanderThumbnails::ImageFile* SkylanderThumbnails::FindImage(const FileIndex& index, uint32 ids)
{
	const uint16 id = ids >> 16;
	const uint16 variant = ids & 0xFFFF;
	if (const auto info = nsyshid::g_skylanderInfo.find({id, variant}); info != nsyshid::g_skylanderInfo.end())
	{
		if (const auto file = index.find(NormalizeName(info->second.name)); file != index.end())
			return &file->second;
	}
	const auto file = index.find(fmt::format("{}_{}", id, variant));
	return file != index.end() ? &file->second : nullptr;
}

std::unique_ptr<wxImage> SkylanderThumbnails::LoadSource(const ImageFile& file, int maxSize)
{
	const auto data = FileStream::LoadIntoMemory(file.path);
	if (!data || data->empty())
		return nullptr;
	wxMemoryInputStream stream(data->data(), data->size());
	wxImage image;
	// the format is detected from the content
	if (!image.LoadFile(stream, wxBITMAP_TYPE_ANY) || !image.IsOk())
		return nullptr;
	return FitImage(image, maxSize);
}

// Always returns a deep copy because the reference counting of wxImage isn't thread-safe
std::unique_ptr<wxImage> SkylanderThumbnails::FitImage(const wxImage& image, int size)
{
	auto result = std::make_unique<wxImage>(image.Copy());
	const int width = image.GetWidth();
	const int height = image.GetHeight();
	if (width > size || height > size)
	{
		const double scale = (double)size / std::max(width, height);
		result->Rescale(std::max(1, (int)std::lround(width * scale)), std::max(1, (int)std::lround(height * scale)), wxIMAGE_QUALITY_HIGH);
	}
	return result;
}

void SkylanderThumbnails::WorkerThread()
{
	SetThreadName("SkyThumbnails");
	// broken image files are treated like missing ones, this only affects the current thread
	wxLogNull noLog;

	FileIndex index;
	bool hasIndex = false;
	// images as large as the largest thumbnail, so that changing the size doesn't require reading the files again
	std::unordered_map<uint32, std::unique_ptr<wxImage>> sources;
	const auto getSource = [&](uint32 ids) -> const wxImage* {
		auto source = sources.find(ids);
		if (source == sources.end())
		{
			const ImageFile* file = FindImage(index, ids);
			source = sources.emplace(ids, file ? LoadSource(*file, m_maxSize) : nullptr).first;
		}
		return source->second.get();
	};
	// figures whose images are loaded while there is nothing else to do, so that searching and filtering doesn't have to wait for the disk
	std::vector<uint32> preloadQueue;

	std::unique_lock lock(m_mutex);
	while (true)
	{
		m_condition.wait(lock, [&] { return m_stop || m_scanRequest || (hasIndex && !m_loadRequests.empty()) || !preloadQueue.empty(); });
		if (m_stop)
			return;

		if (m_scanRequest)
		{
			const fs::path directory = std::move(*m_scanRequest);
			m_scanRequest.reset();
			lock.unlock();
			FileIndex newIndex = BuildIndex(directory);
			const bool hasChanged = !hasIndex || newIndex != index;
			lock.lock();
			hasIndex = true;
			if (!hasChanged)
				continue;
			index = std::move(newIndex);
			sources.clear();
			preloadQueue.clear();
			for (const auto& [idVariant, info] : nsyshid::g_skylanderInfo)
				preloadQueue.emplace_back(uint32(idVariant.first) << 16 | idVariant.second);
			std::reverse(preloadQueue.begin(), preloadQueue.end()); // handled from back to front
			m_loadRequests.clear();
			m_results.clear();
			m_resultsInvalidated = true;
		}
		else if (!m_loadRequests.empty())
		{
			LoadedImage result{m_loadRequests.back(), m_requestedSize, nullptr};
			m_loadRequests.pop_back();
			lock.unlock();
			if (const wxImage* source = getSource(result.ids))
				result.image = FitImage(*source, result.size);
			lock.lock();
			m_results.emplace_back(std::move(result));
		}
		else
		{
			const uint32 ids = preloadQueue.back();
			preloadQueue.pop_back();
			lock.unlock();
			getSource(ids);
			lock.lock();
			continue;
		}

		if (!m_notificationPending)
		{
			m_notificationPending = true;
			CallAfter(&SkylanderThumbnails::OnWorkerResults);
		}
	}
}

void SkylanderThumbnails::OnWorkerResults()
{
	std::vector<LoadedImage> results;
	bool invalidated;
	{
		std::lock_guard lock(m_mutex);
		results.swap(m_results);
		invalidated = std::exchange(m_resultsInvalidated, false);
		m_notificationPending = false;
		if (invalidated)
		{
			// requests which were made after the rescan are either still queued or part of the results
			m_requested.clear();
			m_requested.insert(m_loadRequests.begin(), m_loadRequests.end());
		}
	}

	if (invalidated)
		m_thumbnails.clear();

	std::vector<uint32> changed;
	for (auto& result : results)
	{
		m_requested.erase(result.ids);
		m_thumbnails.insert_or_assign(result.ids, Thumbnail{result.image ? wxBitmap(*result.image) : wxBitmap(), result.size});
		changed.emplace_back(result.ids);
	}

	if (invalidated)
		m_onChanged({});
	else if (!changed.empty())
		m_onChanged(changed);
}
