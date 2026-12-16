#include "SkylanderGallery.h"

#include "Cafe/OS/libs/nsyshid/SkylanderData.h"
#include "wxgui/helpers/wxHelpers.h"

#include <wx/control.h>
#include <wx/dcclient.h>
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/settings.h>
#include <wx/tokenzr.h>
#include <wx/wrapsizer.h>

constexpr int TILE_PADDING = 6;
constexpr int TILE_MARGIN = 2;
constexpr int ELEMENT_BAND_HEIGHT = 5;
constexpr int MAX_NAME_LINES = 3;
// Enough for the maximum thumbnail size on a display with a scale of 200%
constexpr int MAX_IMAGE_SIZE = SkylanderGallery::MAX_THUMBNAIL_SIZE * 2;

namespace
{
	const nsyshid::SkylanderInfo* GetInfo(uint32 ids)
	{
		const auto it = nsyshid::g_skylanderInfo.find({(uint16)(ids >> 16), (uint16)(ids & 0xFFFF)});
		return it != nsyshid::g_skylanderInfo.end() ? &it->second : nullptr;
	}

	wxColour GetGameColour(uint32 ids, bool isDarkTheme)
	{
		using nsyshid::SkylanderGame;
		if (const auto* info = GetInfo(ids))
		{
			switch (info->game)
			{
			case SkylanderGame::SpyrosAdv:
				return isDarkTheme ? wxColour(10, 42, 90) : wxColour(240, 255, 240);
			case SkylanderGame::Giants:
				return isDarkTheme ? wxColour(120, 16, 12) : wxColour(255, 240, 215);
			case SkylanderGame::SwapForce:
				return isDarkTheme ? wxColour(28, 45, 12) : wxColour(240, 245, 255);
			case SkylanderGame::TrapTeam:
				return isDarkTheme ? wxColour(0, 56, 76) : wxColour(255, 240, 240);
			case SkylanderGame::Superchargers:
				return isDarkTheme ? wxColour(90, 12, 12) : wxColour(247, 228, 215);
			default:
				break;
			}
		}
		return isDarkTheme ? wxColour(32, 32, 32) : wxColour(255, 255, 255);
	}

	wxColour GetElementColour(uint32 ids)
	{
		using nsyshid::SkylanderElement;
		if (const auto* info = GetInfo(ids))
		{
			switch (info->element)
			{
			case SkylanderElement::Magic:
				return wxColour(142, 68, 190);
			case SkylanderElement::Fire:
				return wxColour(224, 72, 32);
			case SkylanderElement::Air:
				return wxColour(120, 200, 235);
			case SkylanderElement::Life:
				return wxColour(84, 168, 52);
			case SkylanderElement::Undead:
				return wxColour(96, 100, 124);
			case SkylanderElement::Earth:
				return wxColour(150, 98, 48);
			case SkylanderElement::Water:
				return wxColour(36, 108, 208);
			case SkylanderElement::Tech:
				return wxColour(236, 150, 28);
			case SkylanderElement::Dark:
				return wxColour(52, 44, 72);
			case SkylanderElement::Light:
				return wxColour(246, 222, 120);
			default:
				break;
			}
		}
		return wxColour(128, 128, 128);
	}

	wxString GetInitials(const wxString& name)
	{
		// ignore the variant, which is in parentheses
		const wxArrayString words = wxStringTokenize(name.BeforeFirst('('), " -", wxTOKEN_STRTOK);
		if (words.empty())
			return name.Left(1).Upper();
		if (words.size() == 1)
			return words[0].Left(2);
		return (words[0].Left(1) + words[1].Left(1)).Upper();
	}
} // namespace

class SkylanderTile : public wxWindow
{
  public:
	SkylanderTile(SkylanderGallery* gallery)
		: m_gallery(gallery)
	{
		// has to be set before the window is created
		SetBackgroundStyle(wxBG_STYLE_PAINT);
		Create(gallery, wxID_ANY, wxDefaultPosition, gallery->m_tileSize, wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE);
		SetMinSize(gallery->m_tileSize);

		Bind(wxEVT_PAINT, &SkylanderTile::OnPaint, this);
		Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent&) { SetHovered(true); });
		Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent&) { SetHovered(false); });
		Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) { m_isPressed = true; });
		// the first click already loads the figure, so don't react to the second click of a double click
		Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent&) { m_isPressed = false; });
		Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
			if (std::exchange(m_isPressed, false) && GetClientRect().Contains(event.GetPosition()))
			{
				// Loading a figure can open message boxes and change the item of this tile
				m_gallery->CallAfter([gallery = m_gallery, item = m_item] { gallery->m_onClick(item); });
			}
		});
	}

	// The gallery would scroll to a tile when it receives the focus
	bool AcceptsFocus() const override { return false; }

	const SkylanderGalleryItem& GetItem() const { return m_item; }

	void SetItem(const SkylanderGalleryItem& item)
	{
		if (m_item == item)
			return;
		if (m_item.name != item.name)
			SetToolTip(item.name); // long names are truncated
		if (!m_item.IsSameFigure(item))
			m_isPressed = false;
		m_item = item;
		m_nameLines.clear();
		Refresh();
	}

	void UpdateSize()
	{
		SetMinSize(m_gallery->m_tileSize);
		m_nameLines.clear();
		Refresh();
	}

  private:
	void SetHovered(bool isHovered)
	{
		m_isHovered = isHovered;
		if (!isHovered)
			m_isPressed = false;
		Refresh();
	}

	// Splits the name into lines. Text which doesn't fit is replaced by an ellipsis
	void WrapName(wxDC& dc, int width)
	{
		const wxArrayString words = wxStringTokenize(m_item.name, " ", wxTOKEN_STRTOK);
		for (size_t i = 0; i < words.size(); i++)
		{
			if (!m_nameLines.empty())
			{
				const wxString line = m_nameLines.back() + " " + words[i];
				// append everything that is left to the last line so that it gets truncated
				if (m_nameLines.size() == MAX_NAME_LINES || dc.GetTextExtent(line).x <= width)
				{
					m_nameLines.back() = line;
					continue;
				}
			}
			m_nameLines.emplace_back(words[i]);
		}
		for (auto& line : m_nameLines)
			line = wxControl::Ellipsize(line, dc, wxELLIPSIZE_END, width);
	}

	void DrawProgress(wxDC& dc, int width, int y)
	{
		if (!m_item.progress)
			return;
		const wxString level = formatWxString(_("Lv. {}"), m_item.progress->level);
		wxString text = level + wxString(L" \u00B7 ") + wxString::Format("%d", (int)m_item.progress->gold);
		if (dc.GetTextExtent(text).x > width - 2 * FromDIP(TILE_MARGIN))
			text = level;
		dc.SetTextForeground(m_gallery->m_isDarkTheme ? wxColour(255, 205, 80) : wxColour(140, 85, 0));
		dc.DrawText(text, (width - dc.GetTextExtent(text).x) / 2, y);
	}

	void DrawPlaceholder(wxGraphicsContext& gc, const wxRect& rect, bool isMissing)
	{
		const bool isDarkTheme = m_gallery->m_isDarkTheme;
		gc.SetPen(*wxTRANSPARENT_PEN);
		gc.SetBrush(wxBrush(isDarkTheme ? wxColour(72, 72, 72) : wxColour(205, 205, 205)));
		gc.DrawRoundedRectangle(rect.x, rect.y, rect.width, rect.height, rect.width / 8.0);
		if (!isMissing)
			return; // still loading

		wxFont font = GetFont().Bold();
		font.SetPixelSize(wxSize(0, rect.height * 2 / 5));
		gc.SetFont(font, isDarkTheme ? wxColour(170, 170, 170) : wxColour(110, 110, 110));
		const wxString initials = GetInitials(m_item.name);
		double width, height;
		gc.GetTextExtent(initials, &width, &height);
		gc.DrawText(initials, rect.x + (rect.width - width) / 2.0, rect.y + (rect.height - height) / 2.0);
	}

	void OnPaint(wxPaintEvent&)
	{
		wxAutoBufferedPaintDC dc(this);
		const wxSize size = GetClientSize();
		const int padding = FromDIP(TILE_PADDING);
		const int bandHeight = FromDIP(ELEMENT_BAND_HEIGHT);
		const bool isDarkTheme = m_gallery->m_isDarkTheme;

		dc.SetPen(*wxTRANSPARENT_PEN);
		dc.SetBrush(wxBrush(GetGameColour(m_item.ids, isDarkTheme)));
		dc.DrawRectangle(0, 0, size.x, size.y);
		dc.SetBrush(wxBrush(GetElementColour(m_item.ids)));
		dc.DrawRectangle(0, 0, size.x, bandHeight);

		dc.SetFont(GetFont());
		dc.SetTextForeground(isDarkTheme ? wxColour(220, 220, 220) : wxColour(0, 0, 0));
		if (m_nameLines.empty())
			WrapName(dc, size.x - 2 * padding);
		const int imageSize = FromDIP(m_gallery->m_thumbnailSize);
		const wxRect imageRect((size.x - imageSize) / 2, bandHeight + padding, imageSize, imageSize);
		int textY = imageRect.y + imageRect.height + padding;
		for (const auto& line : m_nameLines)
		{
			dc.DrawText(line, (size.x - dc.GetTextExtent(line).x) / 2, textY);
			textY += m_gallery->m_lineHeight;
		}
		DrawProgress(dc, size.x, textY);

		std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
		if (!gc)
			return;

		const auto* thumbnail = m_gallery->m_thumbnails.Get(m_item.ids);
		if (thumbnail && thumbnail->bitmap.IsOk())
		{
			const double bitmapWidth = thumbnail->bitmap.GetWidth();
			const double bitmapHeight = thumbnail->bitmap.GetHeight();
			const double scale = imageSize / std::max(bitmapWidth, bitmapHeight);
			const double width = bitmapWidth * scale;
			const double height = bitmapHeight * scale;
			gc->DrawBitmap(thumbnail->bitmap, imageRect.x + (imageSize - width) / 2.0, imageRect.y + (imageSize - height) / 2.0, width, height);
		}
		else
		{
			DrawPlaceholder(*gc, imageRect, thumbnail != nullptr);
		}

		DrawOutline(*gc, size);
	}

	void DrawOutline(wxGraphicsContext& gc, const wxSize& size)
	{
		wxColour colour = wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT);
		if (m_gallery->m_isDarkTheme)
			colour = colour.ChangeLightness(165); // has to stand out from the dark game colours
		int width;
		if (m_gallery->m_activeIds == m_item.ids)
			width = FromDIP(4);
		else if (m_gallery->m_loadedIds.contains(m_item.ids))
			width = FromDIP(2);
		else if (m_isHovered)
		{
			width = FromDIP(2);
			colour = wxColour(colour.Red(), colour.Green(), colour.Blue(), 128);
		}
		else
			return;

		wxPen pen(colour, width);
		pen.SetJoin(wxJOIN_MITER);
		gc.SetPen(pen);
		gc.SetBrush(*wxTRANSPARENT_BRUSH);
		gc.DrawRectangle(width / 2.0, width / 2.0, size.x - width, size.y - width);
	}

	SkylanderGallery* m_gallery;
	SkylanderGalleryItem m_item{};
	std::vector<wxString> m_nameLines; // computed when drawing the tile
	bool m_isHovered = false;
	bool m_isPressed = false;
};

SkylanderGallery::SkylanderGallery(wxWindow* parent, int thumbnailSize, std::function<void(const SkylanderGalleryItem&)> onClick)
	: wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxBORDER_THEME),
	  m_onClick(std::move(onClick)),
	  m_thumbnailSize(std::clamp(thumbnailSize, MIN_THUMBNAIL_SIZE, MAX_THUMBNAIL_SIZE)),
	  m_isDarkTheme(wxSystemSettings::GetAppearance().IsDark()),
	  m_thumbnails(MAX_IMAGE_SIZE, [this](const std::vector<uint32>& ids) { OnThumbnailsChanged(ids); })
{
	m_sizer = new wxWrapSizer(wxHORIZONTAL, wxREMOVE_LEADING_SPACES);
	SetSizer(m_sizer);
	// UpdateGrid sets the virtual size instead, because the minimum size of a wrap sizer doesn't depend on the available width
	SetAutoLayout(false);
	SetMinSize(FromDIP(wxSize(480, 320)));
	// a scrollbar that comes and goes would change the available width and therefore the height of the grid
	ShowScrollbars(wxSHOW_SB_NEVER, wxSHOW_SB_ALWAYS);
	UpdateTileMetrics();

	Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
		UpdateGrid();
		event.Skip();
	});
	Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& event) {
		SetThumbnailSize(m_thumbnailSize);
		event.Skip();
	});
	Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent& event) {
		m_isDarkTheme = wxSystemSettings::GetAppearance().IsDark();
		Refresh();
		event.Skip();
	});
}

void SkylanderGallery::SetItems(std::vector<SkylanderGalleryItem> items)
{
	if (items == m_items)
		return;
	const bool hasSameFigures = std::equal(items.begin(), items.end(), m_items.begin(), m_items.end(), [](const auto& a, const auto& b) { return a.IsSameFigure(b); });
	m_items = std::move(items);
	if (hasSameFigures)
	{
		// only the progress has changed, so keep the scroll position
		for (size_t i = 0; i < m_items.size(); i++)
			m_tiles[i]->SetItem(m_items[i]);
		return;
	}

	Freeze();
	while (m_tiles.size() < m_items.size())
	{
		m_tiles.emplace_back(new SkylanderTile(this));
		m_sizer->Add(m_tiles.back(), 0, wxALL, FromDIP(TILE_MARGIN));
	}
	for (size_t i = 0; i < m_items.size(); i++)
	{
		m_tiles[i]->SetItem(m_items[i]);
		m_tiles[i]->Show();
	}
	for (size_t i = m_items.size(); i < m_tiles.size(); i++)
		m_tiles[i]->Hide();
	Scroll(0, 0);
	UpdateGrid();
	Thaw();
}

void SkylanderGallery::SetThumbnailSize(int size)
{
	m_thumbnailSize = std::clamp(size, MIN_THUMBNAIL_SIZE, MAX_THUMBNAIL_SIZE);
	UpdateTileMetrics();

	Freeze();
	for (auto* tile : m_tiles)
		tile->UpdateSize();
	UpdateGrid();
	Thaw();
}

void SkylanderGallery::ScanImages(const fs::path& directory)
{
	m_thumbnails.Scan(directory);
}

void SkylanderGallery::SetLoadedFigures(std::optional<uint32> activeIds, std::set<uint32> loadedIds)
{
	m_activeIds = activeIds;
	m_loadedIds = std::move(loadedIds);
	for (size_t i = 0; i < m_items.size(); i++)
		m_tiles[i]->Refresh();
}

#ifdef __WXMSW__
void SkylanderGallery::ScrollWindow(int dx, int dy, const wxRect* rect)
{
	wxScrolledWindow::ScrollWindow(dx, dy, rect);
	// Windows limits the coordinates of child windows to 16 bits, so tiles which were further away than that have to be moved to their actual position
	if (GetVirtualSize().y > std::numeric_limits<sint16>::max())
		Layout();
}
#endif

void SkylanderGallery::UpdateTileMetrics()
{
	const int imageSize = FromDIP(m_thumbnailSize);
	const int padding = FromDIP(TILE_PADDING);
	m_lineHeight = GetCharHeight();
	m_tileSize = wxSize(imageSize + 2 * padding, FromDIP(ELEMENT_BAND_HEIGHT) + imageSize + 3 * padding + (MAX_NAME_LINES + 1) * m_lineHeight);
	SetScrollRate(0, std::max(1, m_tileSize.y / 4));
}

void SkylanderGallery::UpdateGrid()
{
	// the scale factor can change, and on Wayland it isn't known until the window is shown
	m_thumbnails.SetSize((int)std::lround(FromDIP(m_thumbnailSize) * GetContentScaleFactor()));

	const int width = GetClientSize().x;
	const int margin = 2 * FromDIP(TILE_MARGIN);
	const int columns = std::max(1, width / (m_tileSize.x + margin));
	const int rows = ((int)m_items.size() + columns - 1) / columns;
	SetVirtualSize(width, rows * (m_tileSize.y + margin));
	Layout();
}

void SkylanderGallery::OnThumbnailsChanged(const std::vector<uint32>& ids)
{
	const std::set<uint32> changed(ids.begin(), ids.end());
	for (size_t i = 0; i < m_items.size(); i++)
	{
		if (changed.empty() || changed.contains(m_items[i].ids))
			m_tiles[i]->Refresh();
	}
}
