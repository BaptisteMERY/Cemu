#include "SkylanderGallery.h"

#include "Cafe/OS/libs/nsyshid/SkylanderData.h"
#include "wxgui/helpers/wxHelpers.h"

#include <wx/control.h>
#include <wx/dcclient.h>
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <wx/settings.h>
#include <wx/tokenzr.h>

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

	// Splits the name into lines. Text which doesn't fit is replaced by an ellipsis
	std::vector<wxString> WrapName(const wxString& name, const wxDC& dc, int width)
	{
		std::vector<wxString> lines;
		const wxArrayString words = wxStringTokenize(name, " ", wxTOKEN_STRTOK);
		for (size_t i = 0; i < words.size(); i++)
		{
			if (!lines.empty())
			{
				const wxString line = lines.back() + " " + words[i];
				// append everything that is left to the last line so that it gets truncated
				if (lines.size() == MAX_NAME_LINES || dc.GetTextExtent(line).x <= width)
				{
					lines.back() = line;
					continue;
				}
			}
			lines.emplace_back(words[i]);
		}
		for (auto& line : lines)
			line = wxControl::Ellipsize(line, dc, wxELLIPSIZE_END, width);
		return lines;
	}
} // namespace

SkylanderGallery::SkylanderGallery(wxWindow* parent, int thumbnailSize, std::function<void(const SkylanderGalleryItem&)> onClick)
	: m_onClick(std::move(onClick)),
	  m_thumbnailSize(std::clamp(thumbnailSize, MIN_THUMBNAIL_SIZE, MAX_THUMBNAIL_SIZE)),
	  m_isDarkTheme(wxSystemSettings::GetAppearance().IsDark()),
	  m_thumbnails(MAX_IMAGE_SIZE, [this](const std::vector<uint32>& ids) { OnThumbnailsChanged(ids); })
{
	// has to be set before the window is created
	SetBackgroundStyle(wxBG_STYLE_PAINT);
	Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxBORDER_THEME);
	SetMinSize(FromDIP(wxSize(480, 320)));
	// a scrollbar that comes and goes would change the available width and therefore the height of the grid
	ShowScrollbars(wxSHOW_SB_NEVER, wxSHOW_SB_ALWAYS);
	UpdateTileMetrics();

	Bind(wxEVT_PAINT, &SkylanderGallery::OnPaint, this);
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

	const auto onMouseMoved = [this](wxMouseEvent& event) {
		m_mousePosition = event.GetPosition();
		UpdateHoveredTile();
		event.Skip();
	};
	Bind(wxEVT_ENTER_WINDOW, onMouseMoved);
	Bind(wxEVT_MOTION, onMouseMoved);
	Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& event) {
		m_mousePosition.reset();
		m_pressedTile.reset();
		UpdateHoveredTile();
		event.Skip();
	});
	Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
		m_pressedTile = FindTile(event.GetPosition());
		event.Skip();
	});
	// the first click already loads the figure, so don't react to the second click of a double click
	Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent&) { m_pressedTile.reset(); });
	Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& event) {
		const auto pressedTile = std::exchange(m_pressedTile, std::nullopt);
		if (pressedTile && pressedTile == FindTile(event.GetPosition()))
		{
			// Loading a figure can open message boxes and change the items
			CallAfter([this, item = m_items[*pressedTile]] { m_onClick(item); });
		}
		event.Skip();
	});
}

void SkylanderGallery::SetItems(std::vector<SkylanderGalleryItem> items)
{
	if (items == m_items)
		return;
	const bool hasSameFigures = std::equal(items.begin(), items.end(), m_items.begin(), m_items.end(), [](const auto& a, const auto& b) { return a.IsSameFigure(b); });
	m_items = std::move(items);
	// keep the scroll position if only the progress has changed
	if (!hasSameFigures)
	{
		m_pressedTile.reset();
		m_hoveredTile.reset();
		Scroll(0, 0);
		UpdateGrid();
	}
	Refresh();
}

void SkylanderGallery::SetThumbnailSize(int size)
{
	m_thumbnailSize = std::clamp(size, MIN_THUMBNAIL_SIZE, MAX_THUMBNAIL_SIZE);
	UpdateTileMetrics();
	UpdateGrid();
}

void SkylanderGallery::ScanImages(const fs::path& directory)
{
	m_thumbnails.Scan(directory);
}

void SkylanderGallery::SetLoadedFigures(std::optional<uint32> activeIds, std::set<uint32> loadedIds)
{
	m_activeIds = activeIds;
	m_loadedIds = std::move(loadedIds);
	Refresh();
}

void SkylanderGallery::ScrollWindow(int dx, int dy, const wxRect* rect)
{
	wxScrolledWindow::ScrollWindow(dx, dy, rect);
	UpdateHoveredTile();
}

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
	m_columns = std::max(1, width / (m_tileSize.x + margin));
	const int rows = ((int)m_items.size() + m_columns - 1) / m_columns;
	SetVirtualSize(width, rows * (m_tileSize.y + margin));
	UpdateHoveredTile();
	Refresh();
}

void SkylanderGallery::OnThumbnailsChanged(const std::vector<uint32>& ids)
{
	const std::set<uint32> changed(ids.begin(), ids.end());
	for (size_t i = 0; i < m_items.size(); i++)
	{
		if (changed.empty() || changed.contains(m_items[i].ids))
			RefreshTile(i);
	}
}

wxRect SkylanderGallery::GetTileRect(size_t index) const
{
	const int margin = FromDIP(TILE_MARGIN);
	const wxPoint position((int)(index % m_columns) * (m_tileSize.x + 2 * margin) + margin, (int)(index / m_columns) * (m_tileSize.y + 2 * margin) + margin);
	return wxRect(CalcScrolledPosition(position), m_tileSize);
}

std::optional<size_t> SkylanderGallery::FindTile(const wxPoint& position) const
{
	const int margin = 2 * FromDIP(TILE_MARGIN);
	const wxPoint gridPosition = CalcUnscrolledPosition(position);
	if (gridPosition.x < 0 || gridPosition.y < 0)
		return std::nullopt;
	const int column = gridPosition.x / (m_tileSize.x + margin);
	const size_t index = (size_t)(gridPosition.y / (m_tileSize.y + margin)) * m_columns + column;
	if (column >= m_columns || index >= m_items.size() || !GetTileRect(index).Contains(position))
		return std::nullopt;
	return index;
}

void SkylanderGallery::RefreshTile(std::optional<size_t> index)
{
	if (!index || *index >= m_items.size())
		return;
	const wxRect rect = GetTileRect(*index);
	if (rect.Intersects(GetClientRect()))
		RefreshRect(rect);
}

void SkylanderGallery::UpdateHoveredTile()
{
	const auto tile = m_mousePosition ? FindTile(*m_mousePosition) : std::nullopt;
	if (tile == m_hoveredTile)
		return;
	RefreshTile(m_hoveredTile);
	m_hoveredTile = tile;
	RefreshTile(m_hoveredTile);
	// long names are truncated
	if (tile)
		SetToolTip(m_items[*tile].name);
	else
		UnsetToolTip();
}

void SkylanderGallery::OnPaint(wxPaintEvent&)
{
	wxAutoBufferedPaintDC dc(this);
	dc.SetBackground(wxBrush(GetBackgroundColour()));
	dc.Clear();

	const wxRect updateRect = GetUpdateRegion().GetBox();
	const int rowHeight = m_tileSize.y + 2 * FromDIP(TILE_MARGIN);
	const int firstRow = std::max(0, CalcUnscrolledPosition(updateRect.GetTopLeft()).y / rowHeight);
	const int lastRow = std::max(0, CalcUnscrolledPosition(updateRect.GetBottomRight()).y / rowHeight);
	const size_t begin = std::min(m_items.size(), (size_t)firstRow * m_columns);
	const size_t end = std::min(m_items.size(), (size_t)(lastRow + 1) * m_columns);

	dc.SetFont(GetFont());
	for (size_t i = begin; i < end; i++)
		DrawTile(dc, m_items[i], GetTileRect(i));

	// everything that needs scaling or antialiasing is drawn on top
	std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
	if (!gc)
		return;
	for (size_t i = begin; i < end; i++)
	{
		const wxRect rect = GetTileRect(i);
		DrawTileImage(*gc, m_items[i], rect);
		DrawOutline(*gc, m_items[i], rect, m_hoveredTile == i);
	}
}

void SkylanderGallery::DrawTile(wxDC& dc, const SkylanderGalleryItem& item, const wxRect& rect) const
{
	const int padding = FromDIP(TILE_PADDING);
	const int bandHeight = FromDIP(ELEMENT_BAND_HEIGHT);

	dc.SetPen(*wxTRANSPARENT_PEN);
	dc.SetBrush(wxBrush(GetGameColour(item.ids, m_isDarkTheme)));
	dc.DrawRectangle(rect);
	dc.SetBrush(wxBrush(GetElementColour(item.ids)));
	dc.DrawRectangle(rect.x, rect.y, rect.width, bandHeight);

	int textY = rect.y + bandHeight + FromDIP(m_thumbnailSize) + 2 * padding;
	const auto drawLine = [&](const wxString& line) {
		dc.DrawText(line, rect.x + (rect.width - dc.GetTextExtent(line).x) / 2, textY);
		textY += m_lineHeight;
	};
	dc.SetTextForeground(m_isDarkTheme ? wxColour(220, 220, 220) : wxColour(0, 0, 0));
	for (const auto& line : WrapName(item.name, dc, rect.width - 2 * padding))
		drawLine(line);

	if (item.progress)
	{
		const wxString level = formatWxString(_("Lv. {}"), item.progress->level);
		const wxString levelAndGold = level + wxString(L" \u00B7 ") + wxString::Format("%d", (int)item.progress->gold);
		dc.SetTextForeground(m_isDarkTheme ? wxColour(255, 205, 80) : wxColour(140, 85, 0));
		drawLine(dc.GetTextExtent(levelAndGold).x <= rect.width - 2 * FromDIP(TILE_MARGIN) ? levelAndGold : level);
	}
}

void SkylanderGallery::DrawTileImage(wxGraphicsContext& gc, const SkylanderGalleryItem& item, const wxRect& rect)
{
	const int imageSize = FromDIP(m_thumbnailSize);
	const wxRect imageRect(rect.x + (rect.width - imageSize) / 2, rect.y + FromDIP(ELEMENT_BAND_HEIGHT) + FromDIP(TILE_PADDING), imageSize, imageSize);

	const auto* thumbnail = m_thumbnails.Get(item.ids);
	if (!thumbnail || !thumbnail->bitmap.IsOk())
	{
		DrawPlaceholder(gc, item, imageRect, thumbnail != nullptr);
		return;
	}
	const double bitmapWidth = thumbnail->bitmap.GetWidth();
	const double bitmapHeight = thumbnail->bitmap.GetHeight();
	const double scale = imageSize / std::max(bitmapWidth, bitmapHeight);
	const double width = bitmapWidth * scale;
	const double height = bitmapHeight * scale;
	gc.DrawBitmap(thumbnail->bitmap, imageRect.x + (imageSize - width) / 2.0, imageRect.y + (imageSize - height) / 2.0, width, height);
}

void SkylanderGallery::DrawPlaceholder(wxGraphicsContext& gc, const SkylanderGalleryItem& item, const wxRect& rect, bool isMissing) const
{
	gc.SetPen(*wxTRANSPARENT_PEN);
	gc.SetBrush(wxBrush(m_isDarkTheme ? wxColour(72, 72, 72) : wxColour(205, 205, 205)));
	gc.DrawRoundedRectangle(rect.x, rect.y, rect.width, rect.height, rect.width / 8.0);
	if (!isMissing)
		return; // still loading

	wxFont font = GetFont().Bold();
	font.SetPixelSize(wxSize(0, rect.height * 2 / 5));
	gc.SetFont(font, m_isDarkTheme ? wxColour(170, 170, 170) : wxColour(110, 110, 110));
	const wxString initials = GetInitials(item.name);
	double width, height;
	gc.GetTextExtent(initials, &width, &height);
	gc.DrawText(initials, rect.x + (rect.width - width) / 2.0, rect.y + (rect.height - height) / 2.0);
}

void SkylanderGallery::DrawOutline(wxGraphicsContext& gc, const SkylanderGalleryItem& item, const wxRect& rect, bool isHovered) const
{
	wxColour colour = wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT);
	if (m_isDarkTheme)
		colour = colour.ChangeLightness(165); // has to stand out from the dark game colours
	int width;
	if (m_activeIds == item.ids)
		width = FromDIP(4);
	else if (m_loadedIds.contains(item.ids))
		width = FromDIP(2);
	else if (isHovered)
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
	gc.DrawRectangle(rect.x + width / 2.0, rect.y + width / 2.0, rect.width - width, rect.height - width);
}
