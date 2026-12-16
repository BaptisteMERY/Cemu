#pragma once

#include "SkylanderThumbnails.h"
#include "Cafe/OS/libs/nsyshid/SkylanderProgress.h"

#include <functional>
#include <set>
#include <vector>

#include <wx/scrolwin.h>

class wxGraphicsContext;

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
// The tiles are drawn instead of being separate windows, because moving hundreds of windows is very slow on Windows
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

	void ScrollWindow(int dx, int dy, const wxRect* rect = nullptr) override;

  private:
	void UpdateTileMetrics();
	void UpdateGrid();
	void OnThumbnailsChanged(const std::vector<uint32>& ids);

	// in client coordinates, so it depends on the scroll position
	wxRect GetTileRect(size_t index) const;
	std::optional<size_t> FindTile(const wxPoint& position) const;
	void RefreshTile(std::optional<size_t> index);
	// Has to be called when the mouse or the tiles below it have moved
	void UpdateHoveredTile();

	void OnPaint(wxPaintEvent& event);
	void DrawTile(wxDC& dc, const SkylanderGalleryItem& item, const wxRect& rect) const;
	void DrawTileImage(wxGraphicsContext& gc, const SkylanderGalleryItem& item, const wxRect& rect);
	void DrawPlaceholder(wxGraphicsContext& gc, const SkylanderGalleryItem& item, const wxRect& rect, bool isMissing) const;
	void DrawOutline(wxGraphicsContext& gc, const SkylanderGalleryItem& item, const wxRect& rect, bool isHovered) const;

	const std::function<void(const SkylanderGalleryItem&)> m_onClick;

	std::vector<SkylanderGalleryItem> m_items;

	int m_thumbnailSize;
	wxSize m_tileSize;
	int m_lineHeight = 0;
	int m_columns = 1;
	bool m_isDarkTheme = false;

	std::optional<wxPoint> m_mousePosition; // only set while the mouse is inside of the window
	std::optional<size_t> m_hoveredTile;
	std::optional<size_t> m_pressedTile;

	std::optional<uint32> m_activeIds;
	std::set<uint32> m_loadedIds;

	SkylanderThumbnails m_thumbnails;
};
