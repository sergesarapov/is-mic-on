// SPDX-License-Identifier: GPL-2.0-or-later
// is-mic-on: an OBS dock that shows whether a microphone source is live
// (green) or muted (red). Click the icon to toggle mute.

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <obs.hpp>
#include <util/platform.h>

#include <QtCore/QPointer>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QLabel>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

OBS_DECLARE_MODULE()

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Is Mic On";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Dock showing a green/red microphone indicator for an audio source.";
}

#define LOG(level, fmt, ...) blog(level, "[is-mic-on] " fmt, ##__VA_ARGS__)

static constexpr const char *kDockId = "is-mic-on-dock";
static constexpr const char *kDockTitle = "Mic Status";

// ---------------------------------------------------------------------------
// Settings (stored in OBS's per-plugin config directory)
// ---------------------------------------------------------------------------

namespace settings {

static std::string path()
{
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}
	char *file = obs_module_config_path("settings.json");
	std::string out = file ? file : "";
	bfree(file);
	return out;
}

static OBSDataAutoRelease load()
{
	std::string p = path();
	obs_data_t *data = p.empty() ? nullptr : obs_data_create_from_json_file_safe(p.c_str(), "bak");
	return OBSDataAutoRelease(data ? data : obs_data_create());
}

static void save(obs_data_t *data)
{
	std::string p = path();
	if (!p.empty())
		obs_data_save_json_safe(data, p.c_str(), "tmp", "bak");
}

} // namespace settings

// ---------------------------------------------------------------------------
// MicIcon: a round badge with a microphone glyph
// ---------------------------------------------------------------------------

class MicIcon : public QWidget {
public:
	enum class State { Unknown, On, Off };

	explicit MicIcon(QWidget *parent = nullptr) : QWidget(parent)
	{
		setMinimumSize(48, 48);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
		setCursor(Qt::PointingHandCursor);
		setToolTip("Click to mute / unmute");
	}

	void setState(State s)
	{
		if (s == state_)
			return;
		state_ = s;
		update();
	}

	std::function<void()> onClick;

	QSize sizeHint() const override { return {160, 160}; }

protected:
	void mouseReleaseEvent(QMouseEvent *e) override
	{
		if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()) && onClick)
			onClick();
	}

	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);

		const qreal s = qMin(width(), height()) - 8.0;
		const qreal cx = width() / 2.0;
		const qreal cy = height() / 2.0;

		QColor bg;
		switch (state_) {
		case State::On:
			bg = QColor(0x22, 0xc5, 0x5e);
			break;
		case State::Off:
			bg = QColor(0xef, 0x44, 0x44);
			break;
		default:
			bg = QColor(0x6b, 0x72, 0x80);
			break;
		}

		// Badge
		p.setPen(Qt::NoPen);
		p.setBrush(bg);
		p.drawEllipse(QPointF(cx, cy), s / 2, s / 2);

		const QColor fg(Qt::white);
		const qreal stroke = s * 0.05;

		// Capsule
		const qreal capW = s * 0.20, capH = s * 0.40;
		p.setBrush(fg);
		p.drawRoundedRect(QRectF(cx - capW / 2, cy - s * 0.32, capW, capH), capW / 2, capW / 2);

		// Holder arc, stem and base
		QPen pen(fg, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
		p.setPen(pen);
		p.setBrush(Qt::NoBrush);
		const QRectF arcRect(cx - s * 0.19, cy - s * 0.22, s * 0.38, s * 0.36);
		QPainterPath arc;
		arc.arcMoveTo(arcRect, 180);
		arc.arcTo(arcRect, 180, 180);
		p.drawPath(arc);
		p.drawLine(QPointF(cx, cy + s * 0.14), QPointF(cx, cy + s * 0.26));
		p.drawLine(QPointF(cx - s * 0.10, cy + s * 0.26), QPointF(cx + s * 0.10, cy + s * 0.26));

		// Slash when muted
		if (state_ == State::Off) {
			const QPointF a(cx - s * 0.26, cy - s * 0.28), b(cx + s * 0.26, cy + s * 0.28);
			p.setPen(QPen(bg, stroke * 2.4, Qt::SolidLine, Qt::RoundCap));
			p.drawLine(a, b);
			p.setPen(pen);
			p.drawLine(a, b);
		}
	}

private:
	State state_ = State::Unknown;
};

// ---------------------------------------------------------------------------
// MicDock: icon + status label + source picker
// ---------------------------------------------------------------------------

class MicDock : public QWidget {
public:
	explicit MicDock(QWidget *parent = nullptr) : QWidget(parent)
	{
		auto *layout = new QVBoxLayout(this);
		layout->setContentsMargins(8, 8, 8, 8);
		layout->setSpacing(6);

		icon_ = new MicIcon(this);
		icon_->onClick = [this] { toggleMute(); };

		label_ = new QLabel(this);
		label_->setAlignment(Qt::AlignCenter);
		QFont f = label_->font();
		f.setBold(true);
		label_->setFont(f);

		combo_ = new QComboBox(this);
		combo_->setToolTip("Audio source to monitor");
		combo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		combo_->setMinimumContentsLength(8);
		QObject::connect(combo_, &QComboBox::activated, this, [this](int) { onUserPicked(); });

		layout->addWidget(icon_, 1);
		layout->addWidget(label_);
		layout->addWidget(combo_);

		signal_handler_t *gsh = obs_get_signal_handler();
		signal_handler_connect(gsh, "source_create", onSourceListChanged, this);
		signal_handler_connect(gsh, "source_remove", onSourceListChanged, this);
		signal_handler_connect(gsh, "source_rename", onSourceListChanged, this);
		signal_handler_connect(gsh, "source_destroy", onSourceDestroy, this);

		refreshList();
	}

	~MicDock() override { shutdown(); }

	// Must run before sources are torn down. Safe to call more than once.
	void shutdown()
	{
		if (shutDown_)
			return;
		shutDown_ = true;

		signal_handler_t *gsh = obs_get_signal_handler();
		if (gsh) {
			signal_handler_disconnect(gsh, "source_create", onSourceListChanged, this);
			signal_handler_disconnect(gsh, "source_remove", onSourceListChanged, this);
			signal_handler_disconnect(gsh, "source_rename", onSourceListChanged, this);
			signal_handler_disconnect(gsh, "source_destroy", onSourceDestroy, this);
		}
		std::lock_guard<std::mutex> lock(mtx_);
		unwatchLocked();
	}

	void refreshList()
	{
		listRefreshQueued_ = false;
		if (shutDown_)
			return;

		struct Entry {
			std::string name, uuid, id;
		};
		std::vector<Entry> entries;
		obs_enum_sources(
			[](void *param, obs_source_t *src) {
				auto *out = static_cast<std::vector<Entry> *>(param);
				if (obs_source_get_type(src) != OBS_SOURCE_TYPE_INPUT)
					return true;
				if (!(obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO))
					return true;
				if (obs_source_removed(src))
					return true;
				out->push_back({obs_source_get_name(src), obs_source_get_uuid(src),
						obs_source_get_id(src)});
				return true;
			},
			&entries);

		OBSDataAutoRelease cfg = settings::load();
		const std::string savedUuid = obs_data_get_string(cfg, "source_uuid");
		const std::string savedName = obs_data_get_string(cfg, "source_name");

		int pick = -1;
		for (size_t i = 0; i < entries.size() && pick < 0; i++)
			if (!savedUuid.empty() && entries[i].uuid == savedUuid)
				pick = int(i);
		for (size_t i = 0; i < entries.size() && pick < 0; i++)
			if (!savedName.empty() && entries[i].name == savedName)
				pick = int(i);
		// Fallback: first macOS audio input device (e.g. the default "Mic/Aux").
		for (size_t i = 0; i < entries.size() && pick < 0; i++)
			if (entries[i].id == "coreaudio_input_capture")
				pick = int(i);
		if (pick < 0 && !entries.empty())
			pick = 0;

		combo_->blockSignals(true);
		combo_->clear();
		for (const Entry &e : entries)
			combo_->addItem(QString::fromStdString(e.name), QString::fromStdString(e.uuid));
		if (entries.empty())
			combo_->addItem("(no audio sources)");
		combo_->setCurrentIndex(pick < 0 ? 0 : pick);
		combo_->setEnabled(!entries.empty());
		combo_->blockSignals(false);

		watchUuid(pick < 0 ? std::string() : entries[pick].uuid);
	}

	void showFloatingIfFirstRun()
	{
		OBSDataAutoRelease cfg = settings::load();
		if (obs_data_get_bool(cfg, "dock_initialized"))
			return;
		obs_data_set_bool(cfg, "dock_initialized", true);
		settings::save(cfg);

		if (auto *dw = qobject_cast<QDockWidget *>(parentWidget())) {
			dw->setFloating(true);
			dw->resize(220, 280);
			dw->show();
			dw->raise();
		}
	}

private:
	// --- watching ---------------------------------------------------------

	void watchUuid(const std::string &uuid)
	{
		OBSSourceAutoRelease src = uuid.empty() ? nullptr : obs_get_source_by_uuid(uuid.c_str());
		{
			std::lock_guard<std::mutex> lock(mtx_);
			if (src && watchedWeak_ && obs_weak_source_references_source(watchedWeak_, src)) {
				// Already watching this one.
			} else {
				unwatchLocked();
				if (src) {
					watchedRaw_ = src;
					watchedWeak_ = obs_source_get_weak_source(src);
					watchedSh_ = obs_source_get_signal_handler(src);
					signal_handler_connect(watchedSh_, "mute", onMute, this);
				}
			}
		}
		refreshState();
	}

	void unwatchLocked()
	{
		if (watchedSh_)
			signal_handler_disconnect(watchedSh_, "mute", onMute, this);
		if (watchedWeak_)
			obs_weak_source_release(watchedWeak_);
		watchedSh_ = nullptr;
		watchedWeak_ = nullptr;
		watchedRaw_ = nullptr;
	}

	OBSSourceAutoRelease currentSource()
	{
		std::lock_guard<std::mutex> lock(mtx_);
		return OBSSourceAutoRelease(watchedWeak_ ? obs_weak_source_get_source(watchedWeak_) : nullptr);
	}

	void refreshState()
	{
		OBSSourceAutoRelease src = currentSource();
		if (!src) {
			icon_->setState(MicIcon::State::Unknown);
			label_->setText("No mic selected");
			return;
		}
		const bool muted = obs_source_muted(src);
		icon_->setState(muted ? MicIcon::State::Off : MicIcon::State::On);
		label_->setText(muted ? "MUTED" : "MIC ON");
		label_->setToolTip(QString::fromUtf8(obs_source_get_name(src)));
	}

	void toggleMute()
	{
		OBSSourceAutoRelease src = currentSource();
		if (src)
			obs_source_set_muted(src, !obs_source_muted(src));
	}

	void onUserPicked()
	{
		const QString uuid = combo_->currentData().toString();
		if (uuid.isEmpty())
			return;
		OBSDataAutoRelease cfg = settings::load();
		obs_data_set_string(cfg, "source_uuid", uuid.toUtf8().constData());
		obs_data_set_string(cfg, "source_name", combo_->currentText().toUtf8().constData());
		settings::save(cfg);
		watchUuid(uuid.toStdString());
	}

	void queueListRefresh()
	{
		// Coalesce bursts (e.g. loading a scene collection creates many sources).
		if (listRefreshQueued_.exchange(true))
			return;
		QMetaObject::invokeMethod(this, [this] { refreshList(); }, Qt::QueuedConnection);
	}

	// --- libobs signal callbacks (may run on any thread) -----------------

	static void onMute(void *data, calldata_t *)
	{
		auto *self = static_cast<MicDock *>(data);
		QMetaObject::invokeMethod(self, [self] { self->refreshState(); }, Qt::QueuedConnection);
	}

	static void onSourceListChanged(void *data, calldata_t *)
	{
		static_cast<MicDock *>(data)->queueListRefresh();
	}

	static void onSourceDestroy(void *data, calldata_t *cd)
	{
		auto *self = static_cast<MicDock *>(data);
		auto *src = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
		bool wasWatched = false;
		{
			std::lock_guard<std::mutex> lock(self->mtx_);
			if (src && src == self->watchedRaw_) {
				// The source's signal handler is still alive here; disconnect
				// before it gets freed.
				self->unwatchLocked();
				wasWatched = true;
			}
		}
		if (wasWatched)
			self->queueListRefresh();
	}

	MicIcon *icon_ = nullptr;
	QLabel *label_ = nullptr;
	QComboBox *combo_ = nullptr;

	std::mutex mtx_;
	obs_source_t *watchedRaw_ = nullptr; // identity only, never dereferenced
	obs_weak_source_t *watchedWeak_ = nullptr;
	signal_handler_t *watchedSh_ = nullptr;

	std::atomic<bool> listRefreshQueued_{false};
	bool shutDown_ = false;
};

// ---------------------------------------------------------------------------
// Module entry points
// ---------------------------------------------------------------------------

static QPointer<MicDock> g_dock;

static void onFrontendEvent(enum obs_frontend_event event, void *)
{
	if (!g_dock)
		return;
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		g_dock->refreshList();
		g_dock->showFloatingIfFirstRun();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		g_dock->refreshList();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		g_dock->shutdown();
		break;
	default:
		break;
	}
}

bool obs_module_load(void)
{
	auto *mainWindow = static_cast<QWidget *>(obs_frontend_get_main_window());
	g_dock = new MicDock(mainWindow);
	if (!obs_frontend_add_dock_by_id(kDockId, kDockTitle, g_dock)) {
		LOG(LOG_WARNING, "failed to add dock");
		delete g_dock;
		return false;
	}
	obs_frontend_add_event_callback(onFrontendEvent, nullptr);
	LOG(LOG_INFO, "loaded");
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(onFrontendEvent, nullptr);
	if (g_dock)
		g_dock->shutdown();
}
