.. _View:

=====================
View
=====================

The view widget is a kind of container that makes switching more convenient. Any new view widget can be created in real time in response to an event(clicking and sliding in all four directions...) and multiple switching effects can be selected. During the switching process, there will be two views in the memory, and after the switching is completed, the undisplayed view will be automatically cleaned up, which can effectively reduce the memory consumption.

.. figure:: https://foruda.gitee.com/images/1753407359429529327/73931f5b_10737458.jpeg
   :align: center
   :width: 1000
   
   View Flowchart

.. figure:: https://foruda.gitee.com/images/1739867379534372641/4058df7c_10737458.gif
   :align: center
   :width: 400
   
   View Switching Diagram


Usage
-------
Register Descriptor of View
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_descriptor_register` function can be used to register descriptor of view in the descriptor list for other view to read and use as a parameter to create the view, via passing in the descriptor's address. The ``gui_view_descriptor`` structure is defined as follows:

.. literalinclude:: ../../../realgui/widget/gui_view/gui_view.h
   :language: c
   :start-after: /* gui_view_descriptor start*/
   :end-before: /* gui_view_descriptor end*/


Get Descriptor of View by Name
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_descriptor_get` function can be used to get the view descriptor with the corresponding ``name``  by passing in the string.


Create View Widget
~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_create` function can be used to establish a view widget.


Set Switch View Event
~~~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_switch_on_event` function can be used to set switch view event. Repeatable settings for a particular event will use the latest descriptor. Specific events include ``GUI_EVENT_TOUCH_CLICKED``, ``GUI_EVENT_KB_SHORT_PRESSED``, ``GUI_EVENT_TOUCH_MOVE_LEFT``, ``GUI_EVENT_TOUCH_MOVE_RIGHT`` and so on. The available switching styles include the following:

.. literalinclude:: ../../../realgui/widget/gui_view/gui_view.h
   :language: c
   :start-after: /* VIEW_SWITCH_STYLE enum start*/
   :end-before: /* VIEW_SWITCH_STYLE enum end*/


Switch View Directly
~~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_switch_direct` function can be used to switch view directly, which can be used in conjunction with events or animations of the child widgets based on view. Note that the switching style is limited to the animation style and cannot be set to the sliding style.


Set Animation Step Length
~~~~~~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_set_animate_step` function can be used to set switching animation step length.


Set Opacity
~~~~~~~~~~~~~
The :cpp:any:`gui_view_set_opacity` function can be used to set opacity of widget, then the overlapping display effect of view can be achieved.


Get Current View Pointer
~~~~~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_get_current` function can be used to get current view pointer, and can be used with :cpp:any:`gui_view_switch_direct` to switch the current view.


Get Next View Pointer
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_get_next` function can be used to get next view pointer during switching.


Entrance Animation
------------------
The entrance animation plays after the view has been switched in. One container covers the whole view and every direct child of the container is one animation unit: the unit moves, turns, scales and fades as a whole, and the widgets created inside it move with it. The container starts playing by itself when the view is shown and is released with the view, there is no destroy call. See ``example/widget/view/entrance_demo/`` for the complete demo, it can be built by selecting ``View Entrance Demo`` in menuconfig.


Create the Container
~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_entrance_create` function creates the container that covers the whole view in the ``on_switch_in`` callback of the view and sets the motion style of the page. The widgets of the page are then organized in groups, for example:

.. literalinclude:: ../../../example/widget/view/entrance_demo/example_view_entrance_demo.c
   :language: c
   :start-after: /* view entrance page start*/
   :end-before: /* view entrance page end*/


Create the Animation Units
~~~~~~~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_entrance_group_create` function creates a group in the container. One group is one animation unit: everything created inside it moves with it, and a group cannot be nested in another group. Touch events are already enabled on a group, so :cpp:any:`gui_obj_add_event_cb` works on it like on a window. For example:

.. literalinclude:: ../../../example/widget/view/entrance_demo/example_view_entrance_demo.c
   :language: c
   :start-after: /* view entrance unit start*/
   :end-before: /* view entrance unit end*/

A leaf widget (image, text, rect...) used as a direct child of the container moves but does not fade: the fade goes through the opacity of the group, so the widgets of the page should be created in groups. At most 16 direct children are animated and the others are shown without any motion; the cap can be lowered at build time with ``-DGUI_VIEW_ENTRANCE_MAX_UNITS``. A child added after the container has been created joins the next :cpp:any:`gui_view_entrance_restart`.


Set the Motion Style
~~~~~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_entrance_set_style` function changes the motion style of the whole page, and :cpp:any:`gui_view_entrance_group_set_style` changes the motion style of one group. The style of a group does not change the play order and the stagger, so ``GUI_VIEW_ENTRANCE_CASCADE`` is not allowed on a group. A style change applies from the next run; call :cpp:any:`gui_view_entrance_restart` to replay with the new style right away, for example:

.. literalinclude:: ../../../example/widget/view/entrance_demo/example_view_entrance_demo.c
   :language: c
   :start-after: /* view entrance replay start*/
   :end-before: /* view entrance replay end*/

The available styles are listed below:

.. literalinclude:: ../../../realgui/widget/gui_view/gui_view_entrance.h
   :language: c
   :start-after: /* gui_view_entrance_style_t enum start*/
   :end-before: /* gui_view_entrance_style_t enum end*/

Use the four direction styles to push in the whole page, rise and pop to emphasize the units one by one, cascade and fromCenter for a wave, and spin for a single element that has to stand out.


Set the Tunables
~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_entrance_set_options` function replaces the tunables of an entrance, including the duration of one unit, the stagger, the fade and the bounce. The structure is defined as follows:

.. literalinclude:: ../../../realgui/widget/gui_view/gui_view_entrance.h
   :language: c
   :start-after: /* gui_view_entrance_options start*/
   :end-before: /* gui_view_entrance_options end*/

The struct is always written as a whole: a field left at 0 is the value 0, not a "keep the default", so start from ``GUI_VIEW_ENTRANCE_OPTIONS_DEFAULT`` when only one or two fields have to change.

``duration_ms`` is the duration of one unit and ``fade_ms`` is the fade duration, 0 means the default value. ``stagger_ms`` is the base gap between two units, rise and pop use 0.6x of it, fromCenter scales it by the distance the unit travels and cascade multiplies it by the row + column index of the unit.

``offset_ratio`` is how far a unit starts from its final position: 0 starts exactly at the final position, 1 exactly at the origin of the style, above 1 starts further away and may begin off screen; rise, pop and cascade have no origin and ignore it.

``bounce`` is how far a unit goes past its final pose before it settles, 0 ~ 100: 0 lands without any rebound, 100 plays the full amount of the style, in between scales it. The amount belongs to the style: a short travel still rebounds by pixels and a card pops on its own size, and the landing takes less of the duration as the bounce grows so the run always ends on the final pose. It also derives the start tilt of the four direction styles, fromCenter and pop; 0 drops both the rebound and the tilt. ``fade`` at 0 makes the units only move.

``auto_replay`` is read when the view is shown and takes effect immediately, every other field applies from the next run.


Playback Control
~~~~~~~~~~~~~~~~~~
The :cpp:any:`gui_view_entrance_finish` function jumps to the end of the animation, called before the first frame it skips the entrance of this switch-in. The :cpp:any:`gui_view_entrance_restart` function replays from the start pose with the current settings and collects the direct children again, so a child added since the last run joins the current one. The :cpp:any:`gui_view_entrance_is_running` function tells whether the entrance is still waiting for the switch to finish or is currently playing.


Example
---------
View
~~~~~~~~~~
Below are four separate C files, each containing a descriptor for the view and the design function.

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

   View Example


API
-----

.. doxygenfile:: gui_view.h

.. doxygenfile:: gui_view_entrance.h

