#pragma once

#include "SkylanderThumbnails.h"
#include "Cafe/OS/libs/nsyshid/SkylanderProgress.h"

#include <functional>
#include <set>
#include <vector>

#include <wx/scrolwin.h>

class SkylanderTile;
class wxWrapSizer;

struct SkylanderGalleryItem
{
	uint32 ids;	   // id << 16 | variant
	wxString name; // text below the image
	fs::path path; // only set if the item represents a specific file
	std::optional<nsyshid::SkylanderProgress> progress;

	bool operator==(const SkylanderGalleryItem&) const = default;
	bool IsSameFigure(const SkylanderGalleryItem& other) const { return ids == other.ids && path == other.path; }
};

// A scrollable grid of figures, each shown as an image with the name and progress below
class SkylanderGallery : public wxScrolledWindow
{
  public:
	static constexpr int MIN_THUMBNAIL_SIZE = 48;
	static constexpr int MAX_THUMBNAIL_SIZE = 256;

	SkylanderGallery(wxWindow* parent, int thumbnailSize, std::function<void(const SkylanderGalleryItem&)> onClick);

	void SetItems(std::vector<SkylanderGalleryItem> items);
	void SetThumbnailSize(int size);
	void ScanImages(const fs::path& directory);

	// Outlines the figure in the active slot, and less prominently the figures in all other slots
	void SetLoadedFigures(std::optional<uint32> activeIds, std::set<uint32> loadedIds);

  private:
	friend class SkylanderTile;

#ifdef __WXMSW__
	void ScrollWindow(int dx, int dy, const wxRect* rect = nullptr) override;
#endif

	void UpdateTileMetrics();
	void UpdateGrid();
	void OnThumbnailsChanged(const std::vector<uint32>& ids);

	const std::function<void(const SkylanderGalleryItem&)> m_onClick;

	wxWrapSizer* m_sizer;
	std::vector<SkylanderGalleryItem> m_items;
	// The tile at each index shows the item at the same index, surplus tiles are hidden
	std::vector<SkylanderTile*> m_tiles;

	int m_thumbnailSize;
	wxSize m_tileSize;
	int m_lineHeight = 0;
	bool m_isDarkTheme = false;

	std::optional<uint32> m_activeIds;
	std::set<uint32> m_loadedIds;

	SkylanderThumbnails m_thumbnails;
};
