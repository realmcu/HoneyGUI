.. _视图 (View):

=====================
视图 (View)
=====================

视图控件 (View) 是一种切换更为便利的容器控件，通过事件响应（点击以及四个方向的滑动等）可以实时创建任一视图控件并可选择多种切换效果。切换过程中内存中会存在两个 view ，切换完成后会自动清理未显示的 view ，可以有效降低内存消耗。

.. figure:: https://foruda.gitee.com/images/1753407359429529327/73931f5b_10737458.jpeg
   :align: center
   :width: 1000
   
   View 流程图

.. figure:: https://foruda.gitee.com/images/1739867379534372641/4058df7c_10737458.gif
   :align: center
   :width: 400
   
   View 切换示意图


用法
-----
注册视图控件描述子
~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_descriptor_register` 函数传入视图控件描述子地址将其注册在描述子列表中供其他视图控件读取使用，作为创建视图控件的参数，其中 ``gui_view_descriptor`` 结构体定义如下：

.. literalinclude:: ../../../realgui/widget/gui_view/gui_view.h
   :language: c
   :start-after: /* gui_view_descriptor start*/
   :end-before: /* gui_view_descriptor end*/

其中 ``keep`` 为 ``true`` 时视图切出后常驻内存，不随切出销毁，并在注册时就预先创建；``use_snapshot`` 为 ``true`` 时切换进出使用缓存的快照渲染，需要额外的 RAM 保存快照缓冲区；``snapshot_data`` 指向保存快照缓冲区指针的指针，用法与 ``pView`` 相同。


获得视图控件描述子
~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_descriptor_get` 函数通过传入字符串获取对应 ``name`` 的视图控件描述子。


通过名称获取视图控件
~~~~~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_get` 函数通过传入字符串获取对应 ``name`` 的视图控件指针。该函数返回的是描述子中 ``pView`` 指向的视图，因此仅在该视图已经创建后有效，视图尚未创建时会触发断言。


创建视图控件
~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_create` 函数可以根据描述子创建一个视图控件。


设置视图切换事件
~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_switch_on_event` 设置视图切换事件，对某一个事件可以重复设置，会使用最新的描述子。具体的事件类型包括 ``GUI_EVENT_TOUCH_CLICKED`` 、 ``GUI_EVENT_KB_SHORT_PRESSED`` 、 ``GUI_EVENT_TOUCH_MOVE_LEFT``、 ``GUI_EVENT_TOUCH_MOVE_RIGHT`` 等。具体的切换风格请参考下列枚举：


.. literalinclude:: ../../../realgui/widget/gui_view/gui_view.h
   :language: c
   :start-after: /* VIEW_SWITCH_STYLE enum start*/
   :end-before: /* VIEW_SWITCH_STYLE enum end*/


立即切换视图
~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_switch_direct` 立即切换视图，可以配合视图控件中子控件的事件或动画使用，注意切换风格仅限于动画风格，不可设置滑动风格。


设置动画步进长度
~~~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_set_animate_step` 设置切换控件时的动画步进长度。


设置透明度
~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_set_opacity` 设置控件透明度，可实现 view 重叠显示效果。


获取当前显示的视图控件指针
~~~~~~~~~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_get_current` 函数可以获取当前显示的视图控件指针，可以搭配 :cpp:any:`gui_view_switch_direct` 使用，将当前 view 切换。


获取切换过程中新创建视图控件指针
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_get_next` 函数可以获取切换过程中新创建视图控件指针。


更新视图快照
~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_update_snapshot_async` 函数异步更新视图快照，描述子中 ``use_snapshot`` 为使能状态的当前视图也会按固定间隔自动更新快照。


使能快照预缓存
~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_enable_precache_snapshot` 函数使能快照预缓存，默认为 ``true``，需要在 :cpp:any:`gui_view_create` 之前调用。使能后当前视图切出时会预先为通过 :cpp:any:`gui_view_switch_on_event` 注册且使能了 ``use_snapshot`` 的相邻视图生成快照，切换时无需等待绘制，代价是同时占用多个视图的快照缓冲区。


清除所有视图快照
~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_clear_all_snapshot_data` 函数释放所有使能了 ``use_snapshot`` 的视图的快照缓冲区，可用于内存紧张时回收 RAM。


设置视图背景颜色
~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_set_bg_color` 函数设置视图背景颜色，默认为黑色。设置的视图是当前视图时立即生效。


使能移动触发区域
~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_enable_trigger_move_region` 函数使能移动触发区域，默认为 ``false``，全局生效且只影响 ``GUI_EVENT_TOUCH_MOVE_*`` 事件。使能后只有在屏幕边缘 20% 的宽高范围内开始的滑动才会触发视图切换，在屏幕中间滑动时不再误触发。


进场动画
--------
进场动画在视图被切换进入后播放，一个进场容器覆盖整个视图，容器下的每个直接子对象是一个动画单元，单元整体移动、旋转、缩放和淡入，单元内创建的控件跟随单元一起运动。容器随视图显示自动播放，并随视图一起释放，没有销毁接口。完整示例见 ``example/widget/view/entrance_demo/``，可在 menuconfig 中选择 ``View Entrance Demo`` 后编译运行。


创建进场容器
~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_entrance_create` 函数在视图的 ``on_switch_in`` 回调中创建覆盖整个视图的进场容器并指定整页的运动风格，之后通过组组织页面上的控件，示例：

.. literalinclude:: ../../../example/widget/view/entrance_demo/example_view_entrance_demo.c
   :language: c
   :start-after: /* view entrance page start*/
   :end-before: /* view entrance page end*/


创建动画单元
~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_entrance_group_create` 函数在容器内创建组，组就是动画单元，组内控件跟随组整体运动，组不能嵌套组，组上默认已使能触摸事件，可以直接使用 :cpp:any:`gui_obj_add_event_cb` 注册回调，示例：

.. literalinclude:: ../../../example/widget/view/entrance_demo/example_view_entrance_demo.c
   :language: c
   :start-after: /* view entrance unit start*/
   :end-before: /* view entrance unit end*/

图像、文本、矩形等叶子控件直接创建在容器下时只会移动不会淡入，淡入通过组的透明度传递到组内控件，因此页面控件应创建在组内。每个容器最多 16 个直接子对象参与动画，超出的直接显示，上限可以在编译时通过 ``-DGUI_VIEW_ENTRANCE_MAX_UNITS`` 调低。容器创建之后再添加的直接子对象在下一次 :cpp:any:`gui_view_entrance_restart` 时才会参与播放。


设置运动风格
~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_entrance_set_style` 函数修改整页的运动风格，使用 :cpp:any:`gui_view_entrance_group_set_style` 函数修改单个组的运动风格，组的风格不改变播放顺序和间隔，因此不能设置为 ``GUI_VIEW_ENTRANCE_CASCADE``。风格的修改在下一次播放时生效，调用 :cpp:any:`gui_view_entrance_restart` 可以立即按新风格重播，示例：

.. literalinclude:: ../../../example/widget/view/entrance_demo/example_view_entrance_demo.c
   :language: c
   :start-after: /* view entrance replay start*/
   :end-before: /* view entrance replay end*/

可用的运动风格如下：

.. literalinclude:: ../../../realgui/widget/gui_view/gui_view_entrance.h
   :language: c
   :start-after: /* gui_view_entrance_style_t enum start*/
   :end-before: /* gui_view_entrance_style_t enum end*/

整页推出用四个方向风格，逐块强调用 rise 和 pop，需要波次感用 cascade 和 fromCenter，spin 适合单独一个醒目元素。


重置组的运动风格
~~~~~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_entrance_group_reset_style` 函数取消单个组的风格覆盖，使其重新跟随整页风格。与把组设置为当前整页风格不同，后者会把组固化在当时的风格上，前者会跟随之后 :cpp:any:`gui_view_entrance_set_style` 的修改。


设置动效参数
~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_entrance_set_options` 函数修改进场动画的参数，包括单元时长、间隔、淡入和回弹等，参数结构体定义如下：

.. literalinclude:: ../../../realgui/widget/gui_view/gui_view_entrance.h
   :language: c
   :start-after: /* gui_view_entrance_options start*/
   :end-before: /* gui_view_entrance_options end*/

结构体总是整体写入，字段填 0 就是值 0，而不是保持默认值，只修改一两个字段时应先取 ``GUI_VIEW_ENTRANCE_OPTIONS_DEFAULT`` 再修改。

``duration_ms`` 是单个单元的动画时长，``fade_ms`` 是淡入时长，0 都表示使用默认值。``stagger_ms`` 是相邻单元的间隔基准值，rise 和 pop 会取 0.6 倍，fromCenter 按单元移动的距离缩放，cascade 按单元的行列索引累乘。

``offset_ratio`` 表示单元从多远的地方开始，0 表示从最终位置开始，1 表示从该风格的起始原点开始，大于 1 表示从更远处开始，可能落在屏幕之外，rise、pop、cascade 没有起始原点会忽略这个值。

``bounce`` 是单元越过落位状态再回收的幅度，0 ~ 100：0 不回弹，100 播放该风格的完整幅度，中间值按比例缩放。幅度由风格自身决定，位移很短时仍按像素回弹，卡片则按自身尺寸弹出；bounce 越大，落位占用的时长越短，回弹占用余下的时长，所以整段动画总是停在最终位置。它同时决定四个方向风格、fromCenter 和 pop 的起始倾斜角度，0 关闭回弹和倾斜。``fade`` 为 0 时只移动不淡入。

``auto_replay`` 在视图显示时读取并立即生效，其余字段从下一次播放开始生效。

使用 :cpp:any:`gui_view_entrance_get_options` 函数可以读回当前使用的参数，只修改一两个字段时先读回再整体写回，避免把其余字段写成 0。


控制播放
~~~~~~~~~~~~~~
使用 :cpp:any:`gui_view_entrance_finish` 函数跳到动画结束位置，在第一帧之前调用相当于本次进场不做动画。使用 :cpp:any:`gui_view_entrance_restart` 函数按当前参数从起始姿态重播，会重新收集直接子对象，因此之后新增的控件会参与这次播放。使用 :cpp:any:`gui_view_entrance_is_running` 函数查询进场动画是否正在等待视图切换完成或正在播放。


示例
-----
视图控件
~~~~~~~~~~
以下是四个单独的 C 文件，每个 C 文件中包含 view 控件的描述子以及 design 函数。

.. literalinclude:: ../../../example/widget/view/example_view_blue.c
   :language: c
   :start-after: /* view blue start*/
   :end-before: /* view blue end*/


.. literalinclude:: ../../../example/widget/view/example_view_white.c
   :language: c
   :start-after: /* view white start*/
   :end-before: /* view white end*/


.. literalinclude:: ../../../example/widget/view/example_view_yellow.c
   :language: c
   :start-after: /* view yellow start*/
   :end-before: /* view yellow end*/


.. literalinclude:: ../../../example/widget/view/example_view_lime.c
   :language: c
   :start-after: /* view lime start*/
   :end-before: /* view lime end*/

.. figure:: https://foruda.gitee.com/images/1753407801497338482/48e631cd_10737458.gif
   :align: center
   :width: 400

   View 示例


API
-----

.. doxygenfile:: gui_view.h

.. doxygenfile:: gui_view_entrance.h

