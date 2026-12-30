#include "stdafx.h"

#include "itunes_preview.h"
#include "itunes_transfer.h"
#include "itunesdb.h"
#include "resource.h"

#include <atomic>
#include <memory>

namespace ipod::itunes
{
	namespace
	{
		struct prompt
		{
			pfc::event done;
			std::atomic<bool> cancelled{false};
			INT_PTR result = IDCANCEL;
			std::vector<preview_item> items;
			std::wstring description, summary;
			bool to_device = false;

			void display_cell(LVITEMW& cell) const
			{
				if (!(cell.mask & LVIF_TEXT) || !cell.pszText || cell.cchTextMax <= 0
					|| cell.iItem < 0 || static_cast<size_t>(cell.iItem) >= items.size())
					return;
				const auto& row = items[cell.iItem];
				if (cell.iSubItem == 2)
				{
					wcsncpy_s(cell.pszText, cell.cchTextMax, row.skipped ? L"Skip" : L"Add", _TRUNCATE);
					return;
				}

				metadb_info_container::ptr info;
				pfc::string8 text;
				if (row.track->get_async_info_ref(info))
					g_print_meta(info->info(), cell.iSubItem == 0 ? "ARTIST" : "TITLE", text);
				if (cell.iSubItem == 1 && text.is_empty())
					text = pfc::string_filename_ext(row.track->get_path());
				wcsncpy_s(cell.pszText, cell.cchTextMax, pfc::stringcvt::string_wide_from_utf8(text).get_ptr(), _TRUNCATE);
			}

			bool init_preview(HWND wnd) const
			{
				SetWindowTextW(wnd, to_device ? L"Preview - Synchronise iPod" : L"Preview - Add to iTunes");
				SetDlgItemTextW(wnd, IDC_SYNC_DESCRIPTION, description.c_str());
				SetDlgItemTextW(wnd, IDC_TOTALADD, summary.c_str());
				SetDlgItemTextW(wnd, IDC_SYNC_NOTE, to_device
					? L"Manual music management is required. Only additions will be made. Sending the same music again may create duplicates."
					: L"Adds music to this PC only. Repeating the transfer may create duplicates.");

				// LVS_OWNERDATA must be set at creation. Reuse the native preview's
				// layout and font, but fetch tags only for rows that need displaying.
				const auto original = GetDlgItem(wnd, IDC_LIST);
				RECT bounds{};
				if (!GetWindowRect(original, &bounds))
					return false;
				MapWindowPoints(nullptr, wnd, reinterpret_cast<POINT*>(&bounds), 2);
				const auto style = GetWindowLongW(original, GWL_STYLE);
				const auto ex_style = GetWindowLongW(original, GWL_EXSTYLE);
				DestroyWindow(original);
				const auto list = CreateWindowExW(ex_style, WC_LISTVIEWW, L"", style | LVS_OWNERDATA,
					bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
					wnd, reinterpret_cast<HMENU>(IDC_LIST), mmh::get_current_instance(), nullptr);
				if (!list)
					return false;
				SendMessageW(list, WM_SETFONT, SendMessageW(wnd, WM_GETFONT, 0, 0), FALSE);
				uih::list_view_set_explorer_theme(list);
				ListView_SetExtendedListViewStyleEx(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER,
					LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
				RECT rect{};
				GetClientRect(list, &rect);
				const int width = rect.right - GetSystemMetrics(SM_CXVSCROLL);
				const int artist = width * 3 / 10, title = width / 2;
				if (uih::list_view_insert_column_text(list, 0, L"Artist", artist) < 0
					|| uih::list_view_insert_column_text(list, 1, L"Title", title) < 0
					|| uih::list_view_insert_column_text(list, 2, L"Action", width - artist - title) < 0)
					return false;
				if (!SendMessageW(list, LVM_SETITEMCOUNT, items.size(), 0))
					return false;
				ListView_SetItemState(list, 0, LVIS_FOCUSED, LVIS_FOCUSED);
				return true;
			}

			static INT_PTR CALLBACK procedure(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
			{
				auto* self = reinterpret_cast<prompt*>(GetWindowLongPtrW(wnd, DWLP_USER));
				try
				{
					switch (msg)
					{
					case WM_INITDIALOG:
						self = reinterpret_cast<prompt*>(lp);
						SetWindowLongPtrW(wnd, DWLP_USER, lp);
						if ((!self->items.empty() && !self->init_preview(wnd)) || !SetTimer(wnd, 1, 200, nullptr))
						{
							EndDialog(wnd, -1);
							return TRUE;
						}
						SendMessageW(wnd, DM_SETDEFID, IDCANCEL, 0);
						SetFocus(GetDlgItem(wnd, IDCANCEL));
						return FALSE;
					case WM_NOTIFY:
						if (self && reinterpret_cast<NMHDR*>(lp)->idFrom == IDC_LIST
							&& reinterpret_cast<NMHDR*>(lp)->code == LVN_GETDISPINFOW)
						{
							self->display_cell(reinterpret_cast<NMLVDISPINFOW*>(lp)->item);
							return TRUE;
						}
						break;
					case WM_COMMAND:
						if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)
						{
							EndDialog(wnd, LOWORD(wp));
							return TRUE;
						}
						break;
					case WM_TIMER:
						if (!self || !self->cancelled)
							break;
						[[fallthrough]];
					case WM_CLOSE:
						EndDialog(wnd, IDCANCEL);
						return TRUE;
					case WM_ERASEBKGND:
						SetWindowLongPtrW(wnd, DWLP_MSGRESULT, TRUE);
						return TRUE;
					case WM_PAINT:
						uih::handle_modern_background_paint(wnd, GetDlgItem(wnd, IDOK));
						return TRUE;
					case WM_CTLCOLORSTATIC:
						SetBkColor(reinterpret_cast<HDC>(wp), GetSysColor(COLOR_WINDOW));
						SetTextColor(reinterpret_cast<HDC>(wp), GetSysColor(COLOR_WINDOWTEXT));
						return reinterpret_cast<INT_PTR>(GetSysColorBrush(COLOR_WINDOW));
					}
				}
				catch (...)
				{
					EndDialog(wnd, -1);
					return TRUE;
				}
				return FALSE;
			}
		};

		bool run_prompt(threaded_process_v2_t& process, const std::shared_ptr<prompt>& data, int resource)
		{
			process.checkpoint();
			// A pending callback may outlive the worker when foobar2000 exits.
			// Never capture the process or its caller's COM objects by reference.
			fbh::queue_main_thread_callback([data, resource, owner = process.get_wnd()] {
				if (!data->cancelled && !core_api::is_shutting_down() && IsWindow(owner))
				{
					if (resource == IDD_ITUNES_START && settings::start_itunes_for_transfers)
						data->result = IDOK;
					else
					{
						modal_dialog_scope scope(owner);
						data->result = DialogBoxParamW(mmh::get_current_instance(), MAKEINTRESOURCEW(resource),
							owner, prompt::procedure, reinterpret_cast<LPARAM>(data.get()));
						if (resource == IDD_ITUNES_START && data->result == IDOK && !data->cancelled)
							settings::start_itunes_for_transfers = true;
					}
				}
				data->done.set_state(true);
			});
			try
			{
				process.get_abort().waitForEvent(data->done);
			}
			catch (...)
			{
				data->cancelled = true;
				throw;
			}
			process.checkpoint();
			if (data->result == -1)
				throw std::runtime_error("Could not display the iPod transfer dialog.");
			return data->result == IDOK;
		}
	}

	bool confirm_startup(threaded_process_v2_t& process)
	{
		return run_prompt(process, std::make_shared<prompt>(), IDD_ITUNES_START);
	}

	bool confirm_transfer(threaded_process_v2_t& process, std::vector<preview_item> items,
		size_t playlist_count, const device* destination)
	{
		if (items.empty() || !playlist_count)
			return false;
		auto data = std::make_shared<prompt>();
		data->items = std::move(items);
		data->to_device = destination != nullptr;
		data->description = destination
			? L"iPod touch (iOS " + destination->version + L")  -  " + destination->name
			: L"iTunes on this PC";
		size_t skipped = 0;
		for (const auto& item : data->items)
			skipped += item.skipped;
		const auto additions = data->items.size() - skipped;
		if (!additions)
			return false;
		data->summary = std::to_wstring(additions) + (additions == 1 ? L" file to add, " : L" files to add, ")
			+ std::to_wstring(skipped) + L" skipped, " + std::to_wstring(playlist_count)
			+ (playlist_count == 1 ? L" new playlist." : L" new playlists.");
		return run_prompt(process, data, IDD_SYNC_CONFIRM);
	}
}
