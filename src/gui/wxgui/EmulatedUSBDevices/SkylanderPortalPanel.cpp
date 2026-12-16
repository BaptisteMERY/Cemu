#include "SkylanderPortalPanel.h"
#include "EmulatedUSBDeviceFrame.h"
#include "SkylanderGallery.h"

#include "config/ActiveSettings.h"
#include "config/CemuConfig.h"
#include "wxgui/helpers/wxHelpers.h"
#include "wxgui/wxHelper.h"
#include "Common/FileStream.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dirdlg.h>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/srchctrl.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

using nsyshid::SkylanderElement;
using nsyshid::SkylanderGame;
using nsyshid::SkylanderType;

SkylanderPortalPanel::SkylanderPortalPanel(wxWindow* parent)
	: wxPanel(parent)
{
	auto* finderSizer = new wxBoxSizer(wxVERTICAL);
	finderSizer->Add(CreatePaths(), 0, wxEXPAND | wxALL, 2);
	auto* gallerySizer = new wxBoxSizer(wxHORIZONTAL);
	gallerySizer->Add(CreateFilters(), 0, wxEXPAND | wxALL, 2);
	gallerySizer->Add(CreateGallery(), 1, wxEXPAND | wxALL, 2);
	finderSizer->Add(gallerySizer, 1, wxEXPAND);

	auto* mainSizer = new wxBoxSizer(wxHORIZONTAL);
	mainSizer->Add(CreateSlots(), 0, wxEXPAND | wxALL, 2);
	mainSizer->Add(finderSizer, 1, wxEXPAND | wxALL, 2);

	auto* sizer = new wxBoxSizer(wxVERTICAL);
	sizer->Add(mainSizer, 1, wxEXPAND);
	sizer->Add(CreateButtons(), 0, wxALIGN_CENTER_HORIZONTAL | wxALL, 2);
	SetSizerAndFit(sizer);

	RestoreSlots();
	UpdateSlots();

	m_progressTimer.Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
		if (IsShownOnScreen() && RefreshProgress())
			UpdateGallery();
	});
	m_progressTimer.Start(2000);
}

wxSizer* SkylanderPortalPanel::CreateSlots()
{
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	auto* emulatePortal = new wxCheckBox(this, wxID_ANY, _("Emulate Skylander Portal"));
	emulatePortal->SetValue(GetConfig().emulated_usb_devices.emulate_skylander_portal);
	emulatePortal->Bind(wxEVT_CHECKBOX, [](wxCommandEvent& event) {
		GetConfig().emulated_usb_devices.emulate_skylander_portal = event.IsChecked();
		GetConfigHandle().Save();
	});
	sizer->Add(emulatePortal, 0, wxALL, 4);

	auto* box = new wxStaticBox(this, wxID_ANY, _("Portal Slots"));
	auto* boxSizer = new wxStaticBoxSizer(box, wxVERTICAL);
	auto* grid = new wxFlexGridSizer(2, 2, 4);
	grid->AddGrowableCol(1);
	for (uint8 i = 0; i < nsyshid::MAX_SKYLANDERS; i++)
	{
		m_slotRadios[i] = new wxRadioButton(box, wxID_ANY, wxString::Format("%s %d", _("Skylander"), i + 1), wxDefaultPosition, wxDefaultSize, i == 0 ? wxRB_GROUP : 0);
		m_slotRadios[i]->Bind(wxEVT_RADIOBUTTON, [this](wxCommandEvent&) { UpdateSlots(); });
		grid->Add(m_slotRadios[i], 0, wxALIGN_CENTER_VERTICAL | wxALL, 2);

		m_slotNames[i] = new wxTextCtrl(box, wxID_ANY, _("None"), wxDefaultPosition, wxDefaultSize, wxTE_READONLY);
		m_slotNames[i]->SetMinSize(FromDIP(wxSize(170, -1)));
		m_slotNames[i]->Disable();
		grid->Add(m_slotNames[i], 1, wxEXPAND);
	}
	m_slotRadios[0]->SetValue(true);
	boxSizer->Add(grid, 1, wxEXPAND | wxALL, 2);
	sizer->Add(boxSizer, 1, wxEXPAND);

	return sizer;
}

wxSizer* SkylanderPortalPanel::CreatePaths()
{
	auto* grid = new wxFlexGridSizer(3, 4, 4);
	grid->AddGrowableCol(1);

	const auto addPath = [&](const wxString& label, const fs::path& path) {
		grid->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
		auto* text = new wxTextCtrl(this, wxID_ANY, wxHelper::FromPath(path), wxDefaultPosition, wxDefaultSize, wxTE_READONLY);
		grid->Add(text, 1, wxEXPAND);
		auto* button = new wxButton(this, wxID_ANY, _("Choose"));
		grid->Add(button, 0);
		return std::pair(text, button);
	};

	wxButton* button;
	std::tie(m_collectionPath, button) = addPath(_("Skylander collection path:"), GetCollectionPath());
	button->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
		fs::path path;
		if (!SelectPath(_("Select the Skylander collection"), GetCollectionPath(), path))
			return;
		GetConfig().emulated_usb_devices.skylander_collection_path = _pathToUtf8(path);
		GetConfigHandle().Save();
		m_collectionPath->ChangeValue(wxHelper::FromPath(path));
		ScanCollection();
		UpdateGallery();
	});

	std::tie(m_imagePath, button) = addPath(_("Skylander image path:"), GetImagePath());
	button->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
		fs::path path;
		if (!SelectPath(_("Select the Skylander images"), GetImagePath(), path))
			return;
		GetConfig().emulated_usb_devices.skylander_image_path = _pathToUtf8(path);
		GetConfigHandle().Save();
		m_imagePath->ChangeValue(wxHelper::FromPath(path));
		m_gallery->ScanImages(path);
	});

	grid->Add(new wxStaticText(this, wxID_ANY, _("Search:")), 0, wxALIGN_CENTER_VERTICAL);
	m_search = new wxSearchCtrl(this, wxID_ANY);
	m_search->ShowCancelButton(true);
	m_search->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { UpdateGallery(); });
	grid->Add(m_search, 1, wxEXPAND);

	return grid;
}

wxSizer* SkylanderPortalPanel::CreateFilters()
{
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	const auto& config = GetConfig().emulated_usb_devices;
	const auto onFilterChanged = [this](wxCommandEvent&) {
		SaveFilters();
		UpdateGallery();
	};

	auto* gameBox = new wxStaticBox(this, wxID_ANY, _("Game"));
	auto* gameSizer = new wxStaticBoxSizer(gameBox, wxVERTICAL);
	const auto addGame = [&](SkylanderGame game, const wxString& name) {
		auto* checkBox = new wxCheckBox(gameBox, wxID_ANY, name);
		checkBox->SetValue((config.skylander_hidden_games & (1u << (uint32)game)) == 0);
		checkBox->Bind(wxEVT_CHECKBOX, onFilterChanged);
		gameSizer->Add(checkBox, 0, wxALL, 2);
		m_gameFilters[(size_t)game] = checkBox;
	};
	addGame(SkylanderGame::SpyrosAdv, _("Spyro's Adventure"));
	addGame(SkylanderGame::Giants, _("Giants"));
	addGame(SkylanderGame::SwapForce, _("Swap Force"));
	addGame(SkylanderGame::TrapTeam, _("Trap Team"));
	addGame(SkylanderGame::Superchargers, _("SuperChargers"));
	sizer->Add(gameSizer, 0, wxEXPAND | wxBOTTOM, 4);

	const auto addRadios = [&](const wxString& title, auto& filters, const auto& names, uint32 selected) {
		static_assert(std::tuple_size_v<std::remove_cvref_t<decltype(filters)>> == std::tuple_size_v<std::remove_cvref_t<decltype(names)>>);
		auto* box = new wxStaticBox(this, wxID_ANY, title);
		auto* boxSizer = new wxStaticBoxSizer(box, wxVERTICAL);
		auto* grid = new wxFlexGridSizer(2, 2, 8);
		for (size_t i = 0; i < filters.size(); i++)
		{
			filters[i] = new wxRadioButton(box, wxID_ANY, names[i], wxDefaultPosition, wxDefaultSize, i == 0 ? wxRB_GROUP : 0);
			filters[i]->Bind(wxEVT_RADIOBUTTON, onFilterChanged);
			grid->Add(filters[i], 0, wxALL, 2);
		}
		filters[selected < filters.size() ? selected : 0]->SetValue(true);
		boxSizer->Add(grid, 0, wxEXPAND);
		sizer->Add(boxSizer, 0, wxEXPAND | wxBOTTOM, 4);
	};
	// in the order of SkylanderElement and SkylanderType
	addRadios(_("Element"), m_elementFilters, std::to_array<wxString>({_("All"), _("Magic"), _("Fire"), _("Air"), _("Life"), _("Undead"), _("Earth"), _("Water"), _("Tech"), _("Dark"), _("Light"), _("Other")}), config.skylander_element_filter);
	addRadios(_("Figure type"), m_typeFilters, std::to_array<wxString>({_("All"), _("Skylander"), _("Giant"), _("Swapper"), _("Trap Master"), _("Mini"), _("Item"), _("Trophy"), _("Vehicle"), _("Trap")}), config.skylander_type_filter);

	m_onlyShowCollection = new wxCheckBox(this, wxID_ANY, _("Only Show Collection"));
	m_onlyShowCollection->SetValue(config.skylander_only_show_collection);
	m_onlyShowCollection->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
		m_onlyShowMissing->SetValue(false);
		SaveFilters();
		UpdateGallery();
	});
	sizer->Add(m_onlyShowCollection, 0, wxALL, 4);

	m_onlyShowMissing = new wxCheckBox(this, wxID_ANY, _("Only Show Missing"));
	m_onlyShowMissing->SetValue(config.skylander_only_show_missing);
	m_onlyShowMissing->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
		m_onlyShowCollection->SetValue(false);
		SaveFilters();
		UpdateGallery();
	});
	sizer->Add(m_onlyShowMissing, 0, wxALL, 4);

	return sizer;
}

wxSizer* SkylanderPortalPanel::CreateGallery()
{
	auto* sizer = new wxBoxSizer(wxVERTICAL);

	const sint32 thumbnailSize = GetConfig().emulated_usb_devices.skylander_thumbnail_size;
	m_gallery = new SkylanderGallery(this, thumbnailSize, [this](const SkylanderGalleryItem& item) { OnGalleryClick(item); });
	sizer->Add(m_gallery, 1, wxEXPAND);

	auto* sizeRow = new wxBoxSizer(wxHORIZONTAL);
	sizeRow->Add(new wxStaticText(this, wxID_ANY, _("Image size:")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
	auto* slider = new wxSlider(this, wxID_ANY, thumbnailSize, SkylanderGallery::MIN_THUMBNAIL_SIZE, SkylanderGallery::MAX_THUMBNAIL_SIZE);
	slider->Bind(wxEVT_SLIDER, [this](wxCommandEvent& event) {
		GetConfig().emulated_usb_devices.skylander_thumbnail_size = event.GetInt();
		m_gallery->SetThumbnailSize(event.GetInt());
	});
	// only write the config file once the slider is released
	slider->Bind(wxEVT_SCROLL_CHANGED, [](wxScrollEvent& event) {
		GetConfigHandle().Save();
		event.Skip();
	});
	sizeRow->Add(slider, 1, wxEXPAND);
	sizer->Add(sizeRow, 0, wxEXPAND | wxTOP, 4);

	return sizer;
}

wxSizer* SkylanderPortalPanel::CreateButtons()
{
	auto* sizer = new wxBoxSizer(wxHORIZONTAL);
	const auto addButton = [&](const wxString& label, auto onClick) {
		auto* button = new wxButton(this, wxID_ANY, label);
		button->Bind(wxEVT_BUTTON, [onClick](wxCommandEvent&) { onClick(); });
		sizer->Add(button, 0, wxALL, 4);
	};
	addButton(_("Load File"), [this] { LoadFromFile(); });
	addButton(_("Create"), [this] { CreateFigure(); });
	addButton(_("Clear Slot"), [this] {
		ClearSlot(GetCurrentSlot());
		SaveSlots();
		UpdateSlots();
	});
	return sizer;
}

fs::path SkylanderPortalPanel::GetCollectionPath()
{
	const std::string path = GetConfig().emulated_usb_devices.skylander_collection_path;
	return path.empty() ? ActiveSettings::GetUserDataPath("skylanders/collection") : _utf8ToPath(path);
}

fs::path SkylanderPortalPanel::GetImagePath()
{
	const std::string path = GetConfig().emulated_usb_devices.skylander_image_path;
	return path.empty() ? ActiveSettings::GetUserDataPath("skylanders/images") : _utf8ToPath(path);
}

bool SkylanderPortalPanel::SelectPath(const wxString& title, const fs::path& currentPath, fs::path& selectedPath)
{
	wxDirDialog dialog(this, title, wxHelper::FromPath(currentPath), wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
	if (dialog.ShowModal() != wxID_OK || dialog.GetPath().empty())
		return false;
	selectedPath = wxHelper::MakeFSPath(dialog.GetPath());
	return true;
}

void SkylanderPortalPanel::ScanFiles()
{
	std::error_code ec;
	fs::create_directories(GetCollectionPath(), ec);
	fs::create_directories(GetImagePath(), ec);

	m_gallery->ScanImages(GetImagePath());
	ScanCollection();
	UpdateGallery();
}

void SkylanderPortalPanel::ScanCollection()
{
	m_collection.clear();
	std::error_code ec;
	for (fs::directory_iterator it(GetCollectionPath(), ec), end; !ec && it != end; it.increment(ec))
	{
		const std::string extension = boost::to_lower_copy(_pathToUtf8(it->path().extension()));
		if (extension != ".sky" && extension != ".bin" && extension != ".dmp" && extension != ".dump")
			continue;
		if (const auto data = ReadFigure(it->path()))
			m_collection.emplace_back(CollectionFile{it->path(), GetFigureIds(*data), nsyshid::GetSkylanderProgress(*data)});
	}
	std::sort(m_collection.begin(), m_collection.end(), [](const CollectionFile& a, const CollectionFile& b) { return a.path < b.path; });
	RefreshProgress();
}

std::optional<std::array<uint8, nsyshid::SKY_FIGURE_SIZE>> SkylanderPortalPanel::ReadFigure(const fs::path& path)
{
	std::error_code ec;
	if (!fs::is_regular_file(path, ec))
		return std::nullopt;
	const std::unique_ptr<FileStream> file(FileStream::openFile2(path));
	std::array<uint8, nsyshid::SKY_FIGURE_SIZE> data;
	if (!file || file->readData(data.data(), data.size()) != data.size())
		return std::nullopt;
	return data;
}

uint32 SkylanderPortalPanel::GetFigureIds(const std::array<uint8, nsyshid::SKY_FIGURE_SIZE>& data)
{
	const uint16 id = uint16(data[0x11]) << 8 | uint16(data[0x10]);
	const uint16 variant = uint16(data[0x1D]) << 8 | uint16(data[0x1C]);
	return uint32(id) << 16 | variant;
}

fs::path SkylanderPortalPanel::FindInCollection(uint32 ids)
{
	const auto find = [&]() -> fs::path {
		for (const auto& file : m_collection)
		{
			if (file.ids != ids)
				continue;
			// the file may have been replaced since the last scan
			if (const auto data = ReadFigure(file.path); data && GetFigureIds(*data) == ids)
				return file.path;
		}
		return {};
	};

	fs::path path = find();
	if (path.empty())
	{
		// or it may have been added
		ScanCollection();
		path = find();
	}
	return path;
}

fs::path SkylanderPortalPanel::CreateInCollection(uint32 ids)
{
	const uint16 id = ids >> 16;
	const uint16 variant = ids & 0xFFFF;
	const std::string name = nsyshid::g_skyportal.FindSkylander(id, variant);
	const fs::path directory = GetCollectionPath();
	std::error_code ec;
	fs::create_directories(directory, ec);

	// CreateSkylander overwrites existing files, so find a name which isn't in use yet
	fs::path path = directory / _utf8ToPath(name + ".sky");
	for (int i = 2; fs::exists(path, ec); i++)
		path = directory / _utf8ToPath(fmt::format("{} ({}).sky", name, i));

	if (!nsyshid::g_skyportal.CreateSkylander(path, id, variant))
	{
		wxMessageBox(_("Failed to create the Skylander file:") + "\n" + wxHelper::FromPath(path), _("Error"), wxOK | wxICON_ERROR, this);
		return {};
	}
	ScanCollection();
	return path;
}

bool SkylanderPortalPanel::RefreshProgress()
{
	bool hasChanged = false;
	for (const auto& slot : m_slots)
	{
		if (!slot)
			continue;
		const auto file = std::find_if(m_collection.begin(), m_collection.end(), [&](const CollectionFile& file) { return file.path == slot->path; });
		if (file == m_collection.end())
			continue;

		// the file may not be up to date while it is in use, so get the data from the portal
		std::array<uint8, nsyshid::SKY_FIGURE_SIZE> data;
		bool isComplete = true;
		for (uint8 block = 0; block < data.size() / 16 && isComplete; block++)
		{
			std::array<uint8, 64> reply{};
			nsyshid::g_skyportal.QueryBlock(slot->portalSlot, block, reply.data());
			isComplete = (reply[1] & 0x10) != 0; // not set if the portal doesn't report the figure
			std::copy_n(reply.begin() + 3, 16, data.begin() + block * 16);
		}
		if (!isComplete || GetFigureIds(data) != slot->ids)
			continue;

		// the game may be in the middle of writing the data
		const auto progress = nsyshid::GetSkylanderProgress(data);
		if (progress && progress != file->progress)
		{
			file->progress = progress;
			hasChanged = true;
		}
	}
	return hasChanged;
}

void SkylanderPortalPanel::SaveFilters()
{
	const auto getSelected = [](const auto& filters) -> uint32 {
		const auto it = std::find_if(filters.begin(), filters.end(), [](const wxRadioButton* filter) { return filter->GetValue(); });
		return it != filters.end() ? (uint32)std::distance(filters.begin(), it) : 0;
	};
	uint32 hiddenGames = 0;
	for (size_t i = 0; i < m_gameFilters.size(); i++)
	{
		if (!m_gameFilters[i]->IsChecked())
			hiddenGames |= 1u << i;
	}

	auto& config = GetConfig().emulated_usb_devices;
	config.skylander_hidden_games = hiddenGames;
	config.skylander_element_filter = getSelected(m_elementFilters);
	config.skylander_type_filter = getSelected(m_typeFilters);
	config.skylander_only_show_collection = m_onlyShowCollection->IsChecked();
	config.skylander_only_show_missing = m_onlyShowMissing->IsChecked();
	GetConfigHandle().Save();
}

void SkylanderPortalPanel::UpdateGallery()
{
	std::vector<SkylanderGalleryItem> items;
	if (m_onlyShowCollection->IsChecked())
	{
		for (const auto& file : m_collection)
		{
			const wxString name = wxHelper::FromPath(file.path.stem());
			if (PassesFilter(name, file.ids))
				items.emplace_back(SkylanderGalleryItem{file.ids, name, file.path, file.progress});
		}
	}
	else
	{
		std::map<uint32, const CollectionFile*> files;
		for (const auto& file : m_collection)
			files.try_emplace(file.ids, &file); // the first one is loaded when clicking the figure
		for (const auto& [idVariant, info] : nsyshid::g_skylanderInfo)
		{
			const uint32 ids = uint32(idVariant.first) << 16 | idVariant.second;
			const auto file = files.find(ids);
			if (file != files.end() && m_onlyShowMissing->IsChecked())
				continue;
			const wxString name = wxString::FromUTF8(info.name);
			if (PassesFilter(name, ids))
				items.emplace_back(SkylanderGalleryItem{ids, name, {}, file != files.end() ? file->second->progress : std::nullopt});
		}
	}
	m_gallery->SetItems(std::move(items));
}

bool SkylanderPortalPanel::PassesFilter(const wxString& name, uint32 ids) const
{
	if (!name.Lower().Contains(m_search->GetValue().Lower()))
		return false;

	const auto info = nsyshid::g_skylanderInfo.find({(uint16)(ids >> 16), (uint16)(ids & 0xFFFF)});
	if (info == nsyshid::g_skylanderInfo.end())
	{
		// nothing is known about the figure, so only show it if there are no restrictions
		return m_elementFilters[0]->GetValue() && m_typeFilters[0]->GetValue() &&
			   std::all_of(m_gameFilters.begin(), m_gameFilters.end(), [](const wxCheckBox* filter) { return filter->IsChecked(); });
	}

	return m_gameFilters[(size_t)info->second.game]->IsChecked() &&
		   (m_elementFilters[0]->GetValue() || m_elementFilters[(size_t)info->second.element]->GetValue()) &&
		   (m_typeFilters[0]->GetValue() || m_typeFilters[(size_t)info->second.type]->GetValue());
}

void SkylanderPortalPanel::OnGalleryClick(const SkylanderGalleryItem& item)
{
	const uint8 slot = GetCurrentSlot();
	if (m_slots[slot] && (item.path.empty() ? m_slots[slot]->ids == item.ids : FindSlot(item.path) == slot))
	{
		ClearSlot(slot);
		SaveSlots();
		UpdateSlots();
		return;
	}

	fs::path path = item.path;
	if (path.empty())
		path = FindInCollection(item.ids);
	if (path.empty())
	{
		const wxString message = formatWxString(_("{} isn't in your collection yet.\nDo you want to create a new file for it?"), item.name.utf8_string());
		if (wxMessageBox(message, _("Create Skylander"), wxYES_NO | wxICON_QUESTION, this) != wxYES)
			return;
		path = CreateInCollection(item.ids);
	}
	if (!path.empty())
		LoadFigure(slot, path);
	SaveSlots();
	// the collection may have changed
	UpdateGallery();
}

void SkylanderPortalPanel::LoadFromFile()
{
	wxFileDialog dialog(this, _("Open Skylander dump"), wxHelper::FromPath(GetCollectionPath()), "",
						"Skylander files (*.sky;*.bin;*.dump;*.dmp)|*.sky;*.bin;*.dump;*.dmp",
						wxFD_OPEN | wxFD_FILE_MUST_EXIST);
	if (dialog.ShowModal() != wxID_OK || dialog.GetPath().empty())
		return;
	LoadFigure(GetCurrentSlot(), wxHelper::MakeFSPath(dialog.GetPath()));
	SaveSlots();
}

void SkylanderPortalPanel::CreateFigure()
{
	CreateSkylanderDialog dialog(this, wxHelper::FromPath(GetCollectionPath()));
	if (dialog.ShowModal() != 1)
		return;
	LoadFigure(GetCurrentSlot(), wxHelper::MakeFSPath(dialog.GetFilePath()));
	SaveSlots();
	ScanCollection();
	UpdateGallery();
}

void SkylanderPortalPanel::LoadFigure(uint8 slot, const fs::path& path)
{
	// Two slots which write to the same file would overwrite each other's progress
	if (const auto usedSlot = FindSlot(path))
	{
		if (*usedSlot == slot)
			return;
		ClearSlot(*usedSlot);
		UpdateSlots();
	}

	auto data = ReadFigure(path);
	std::unique_ptr<FileStream> file(FileStream::openFile2(path, true));
	if (!data || !file)
	{
		const wxString message = file ? _("Failed to read the Skylander file, it is too small:") : _("Failed to open the Skylander file:");
		wxMessageBox(message + "\n" + wxHelper::FromPath(path), _("Error"), wxOK | wxICON_ERROR, this);
		return;
	}

	ClearSlot(slot);
	const uint8 portalSlot = nsyshid::g_skyportal.LoadSkylander(data->data(), std::move(file));
	if (portalSlot < nsyshid::MAX_SKYLANDERS)
		m_slots[slot] = Slot{portalSlot, GetFigureIds(*data), path};
	else
		wxMessageBox(_("There is no space left on the portal."), _("Error"), wxOK | wxICON_ERROR, this);
	UpdateSlots();
}

void SkylanderPortalPanel::ClearSlot(uint8 slot)
{
	if (!m_slots[slot])
		return;
	if (RefreshProgress())
		UpdateGallery();
	nsyshid::g_skyportal.RemoveSkylander(m_slots[slot]->portalSlot);
	m_slots[slot].reset();
}

void SkylanderPortalPanel::SaveSlots()
{
	auto& slots = GetConfig().emulated_usb_devices.skylander_slots;
	static_assert(std::tuple_size_v<std::remove_cvref_t<decltype(slots)>> == nsyshid::MAX_SKYLANDERS);
	for (uint8 i = 0; i < nsyshid::MAX_SKYLANDERS; i++)
		slots[i] = m_slots[i] ? _pathToUtf8(m_slots[i]->path) : std::string();
	GetConfigHandle().Save();
}

void SkylanderPortalPanel::RestoreSlots()
{
	for (uint8 i = 0; i < nsyshid::MAX_SKYLANDERS; i++)
	{
		const fs::path path = _utf8ToPath(GetConfig().emulated_usb_devices.skylander_slots[i].GetValue());
		// the file may have been deleted in the meantime, which isn't worth an error message
		if (!path.empty() && ReadFigure(path))
			LoadFigure(i, path);
	}
}

std::optional<uint8> SkylanderPortalPanel::FindSlot(const fs::path& path) const
{
	for (uint8 i = 0; i < nsyshid::MAX_SKYLANDERS; i++)
	{
		std::error_code ec;
		if (m_slots[i] && fs::equivalent(m_slots[i]->path, path, ec))
			return i;
	}
	return std::nullopt;
}

uint8 SkylanderPortalPanel::GetCurrentSlot() const
{
	for (uint8 i = 0; i < nsyshid::MAX_SKYLANDERS; i++)
	{
		if (m_slotRadios[i]->GetValue())
			return i;
	}
	return 0;
}

void SkylanderPortalPanel::UpdateSlots()
{
	std::set<uint32> loadedIds;
	for (uint8 i = 0; i < nsyshid::MAX_SKYLANDERS; i++)
	{
		wxString name = _("None");
		if (const auto& slot = m_slots[i])
		{
			name = wxString::FromUTF8(nsyshid::g_skyportal.FindSkylander(slot->ids >> 16, slot->ids & 0xFFFF));
			loadedIds.emplace(slot->ids);
		}
		m_slotNames[i]->ChangeValue(name);
	}

	const auto& currentSlot = m_slots[GetCurrentSlot()];
	m_gallery->SetLoadedFigures(currentSlot ? std::optional(currentSlot->ids) : std::nullopt, std::move(loadedIds));
}
