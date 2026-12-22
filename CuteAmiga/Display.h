#pragma once

#include <qwidget.h>
#include <qevent.h>
#include <QImage>
#include <atomic>
#include <mutex>
#include "Monitor.h"
#include "IDragNDropTarget.h"
#include "HardwareInterface.h"

namespace Ui {
class Display;
}

class Display : public QWidget, public DisplayFrame
{
   Q_OBJECT

public:
   Display(QWidget* parent, const QPoint& position, const QSize& size, unsigned int frame_time = 0);
   Display(QWidget* parent);
    ~Display();

    void SetDragnDropTarget(IDragNDropTarget*);
    void SetHardwareIO(HardwareInterface * hardware_io);
    virtual unsigned int * GetFrameBuffer(unsigned int line);

    virtual void HSync();
    virtual void VSync();
    virtual void Add16Pixels(unsigned int*);

    virtual void AFrameIsReady();
    void Init();

    // Frame counting (for unattended runs)
    unsigned int GetFrameCount() const { return frame_count_; }
    // When the given frame is complete, it is copied and FrameLimitReached is emitted. 0 : disabled
    void SetFrameLimit(unsigned int frame_limit) { frame_limit_ = frame_limit; }
    QImage GetLastFrame();

    // Display
    virtual void resizeEvent(QResizeEvent* event);

    // Keyboard
    virtual void keyPressEvent(QKeyEvent * event_keyboard);
    void keyReleaseEvent(QKeyEvent *event_keyboard);

    // Mouse
    virtual void mouseMoveEvent(QMouseEvent* eventMove);
    virtual void mousePressEvent(QMouseEvent* event);
    virtual void mouseReleaseEvent(QMouseEvent* event);

    // Drag'n'drop
    void dragEnterEvent(QDragEnterEvent *event);
    void dropEvent(QDropEvent *event);

public slots:
    void paintEvent(QPaintEvent*);
    void ForceRefresh();

signals:
   void Update();
   void FrameLimitReached();
   

private:
   
   IDragNDropTarget* target_;
   QPixmap pixmap_;
   QImage image_;

   HardwareInterface * hardware_io_;

   // Pixel/line handling
   unsigned int index_current_line_;
   unsigned int * current_line_;
   unsigned int * next_line_;
   unsigned int pixel_current_index_;

   std::atomic<unsigned int> frame_count_{ 0 };
   std::atomic<unsigned int> frame_limit_{ 0 };
   std::mutex last_frame_mutex_;
   QImage last_frame_;
};
