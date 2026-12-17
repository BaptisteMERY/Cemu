#pragma once

#include "Cafe/OS/libs/nsyshid/Skylander.h"
#include "Cafe/OS/libs/nsyshid/SkylanderData.h"
#include "Cafe/OS/libs/nsyshid/SkylanderProgress.h"

#include <array>
#include <optional>
#include <vector>

#include <wx/panel.h>
#include <wx/timer.h>

class SkylanderGallery;
struct SkylanderGalleryItem;
class wxCheckBox;
class wxChoice;
class wxFlexGridSizer;
class wxRadioButton;
class wxSearchCtrl;
class wxSizer;
class wxTextCtrl;
class wxToggleButton;

class SkylanderPortalPanel : public wxPanel
{
  public:
	explicit SkylanderPortalPanel(wxWindow* parent);

	// Looks for figure files and images, everything else only uses the results of the last scan
	void ScanFiles();

  private:
	struct Slot
	{
		uint8 portalSlot;
		uint32 ids; // id << 16 | variant
		fs::path path;
	};

	struct CollectionFile
	{
		fs::path path;
		uint32 ids;
		std::optional<nsyshid::SkylanderProgress> progress;
	};

	wxSizer* CreateToolbar();
	wxSizer* CreatePaths();
	wxSizer* CreateSlots();
	wxSizer* CreateFilters();
	wxSizer* CreateBottomBar();

	static fs::path GetCollectionPath();
	static fs::path GetImagePath();
	// Returns false if the dialog was cancelled
	bool SelectPath(const wxString& title, const fs::path& currentPath, fs::path& selectedPath);

	void ScanCollection();
	static std::optional<std::array<uint8, nsyshid::SKY_FIGURE_SIZE>> ReadFigure(const fs::path& path);
	static uint32 GetFigureIds(const std::array<uint8, nsyshid::SKY_FIGURE_SIZE>& data);
	// Returns an empty path if the collection doesn't contain the figure
	fs::path FindInCollection(uint32 ids);
	// Returns an empty path if the file could not be created
	fs::path CreateInCollection(uint32 ids);

	// Updates the progress of the figures on the portal, which is changed by the game. Returns false if it is still the same
	bool RefreshProgress();

	void SaveFilters();
	void UpdateGallery();
	bool PassesFilter(const wxString& name, uint32 ids) const;

	// Puts the figure into the current slot, or removes it if it is already in there
	void OnGalleryClick(const SkylanderGalleryItem& item);
	void LoadFromFile();
	void CreateFigure();
	// Replaces the figure in the slot
	void LoadFigure(uint8 slot, const fs::path& path);
	void ClearSlot(uint8 slot);
	// The figures stay on the portal when Cemu is restarted
	void SaveSlots();
	void RestoreSlots();

	std::optional<uint8> FindSlot(const fs::path& path) const;
	uint8 GetCurrentSlot() const;
	void UpdateSlots();
	// Only a few slots are needed most of the time, so the others are hidden until they are used
	void UpdateSlotVisibility();
	// Uses as many columns as fit into the width of the panel
	void UpdateSlotColumns();
	// Has to be called when a row was shown or hidden
	void UpdateLayout();

	std::array<std::optional<Slot>, nsyshid::MAX_SKYLANDERS> m_slots;
	std::vector<CollectionFile> m_collection;
	wxTimer m_progressTimer;

	std::array<wxRadioButton*, nsyshid::MAX_SKYLANDERS> m_slotRadios{};
	std::array<wxTextCtrl*, nsyshid::MAX_SKYLANDERS> m_slotNames{};
	wxFlexGridSizer* m_slotGrid;
	wxToggleButton* m_showAllSlots;
	wxSizer* m_pathSizer;
	wxTextCtrl* m_collectionPath;
	wxTextCtrl* m_imagePath;
	wxSearchCtrl* m_search;
	std::array<wxCheckBox*, (size_t)nsyshid::SkylanderGame::COUNT> m_gameFilters{};
	// index 0 stands for all elements or types
	wxChoice* m_elementFilter;
	wxChoice* m_typeFilter;
	// at most one of them is checked
	wxCheckBox* m_onlyShowCollection;
	wxCheckBox* m_onlyShowMissing;
	SkylanderGallery* m_gallery;
};
