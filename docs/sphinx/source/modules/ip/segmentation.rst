Segmentation
============

This module contains the active contour framework used by Fluvel IP for
image segmentation.

It provides contour representations, contour evolution algorithms,
speed models and initialization utilities used to drive level-set based
segmentation workflows.

The framework is designed around a separation between contour evolution,
speed computation and initialization, making it possible to combine
different segmentation strategies while reusing the same underlying
infrastructure.

Architecture
------------

The segmentation framework relies on pluggable speed models.

External speed models can be injected into the active contour engine,
while internal regularization is handled by a dedicated internal model.

.. raw:: html

   <div style="text-align:center;">
     <a href="../../_static/active_contour_speed_models.svg"
        target="_blank">
       <img src="../../_static/active_contour_speed_models.svg"
            style="max-width:300px; width:100%; height:auto;">
     </a>
   </div>

How It Works
------------

.. role:: lin
.. role:: lout

The active contour follows the fast two-cycle algorithm of Shi and Karl (2008):
the level set function is not computed by solving a partial differential
equation, it is approximated by a few integer values and two lists of points,
which keeps the evolution fast enough for real-time video.

Two representations of the contour
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The contour is represented in two ways at once:

* a grid φ (the discrete level set), of the same size as the image, which holds
  only four values:

  * −3 for the inside region
  * −1 for the inner boundary
  * +1 for the outer boundary
  * +3 for the outside region

* two lists of adjacent points for the two boundaries:

  * :lin:`Lin` (φ = −1)
  * :lout:`Lout` (φ = +1)

Only the speeds of the points of the lists are computed, so the grid is never
scanned entirely: the cost follows the length of the contour, not the size of
the image. The grid is still needed, because it keeps the spatial information:
the neighbors of a point are read directly, which a list cannot give. The lists
say where to compute, while the grid says how to move the contour.

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/level_set_lists.svg" target="_blank">
       <img src="../../_static/level_set_lists.svg" alt="The contour as a grid φ and two lists of points"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>


Moving the contour
~~~~~~~~~~~~~~~~~~

The contour moves by one pixel in two half steps: a **switch in** moves it
outward, a **switch out** moves it inward. For a **switch in**, the speeds are first
computed on :lout:`Lout`, which is then scanned. The figure follows the case of a point
**x**: every point of :lout:`Lout` with a strictly positive speed (here **x**) is moved;
it moves to :lin:`Lin` (φ: +1 → −1), and its outside neighbors (φ = +3) join :lout:`Lout`
(φ = +1); once :lout:`Lout` has been scanned, every point of :lin:`Lin` with no outside
neighbor leaves the list (φ = −3).

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/level_set_switch.svg" target="_blank">
       <img src="../../_static/level_set_switch.svg" alt="One half step: switch in, then elimination of redundant points"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>


A **switch out** is the reciprocal procedure: the speeds are computed on :lin:`Lin`, and a
point with a strictly negative speed moves to :lout:`Lout` (φ: −1 → +1). Its inside
neighbors (φ = −3) join :lin:`Lin` (φ = −1), then the points of :lout:`Lout` with no inside
neighbor leave the list (φ = +3).


Data speed
~~~~~~~~~~

Each point of the contour joins the region whose mean, c_in or c_out, is closest
to its own value: here **x** joins the inside and **y** the outside. The speed
measures how much better the point fits the inside than the outside: positive,
the point makes a **switch in**; negative, a **switch out**. In color, the three
components of the chosen color space are compared.

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/chan_vese_speed.svg" target="_blank">
       <img src="../../_static/chan_vese_speed.svg" alt="The Chan–Vese region speed"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>


Smoothing speed
~~~~~~~~~~~~~~~

Each point of :lin:`Lin` and :lout:`Lout` counts the inside and outside pixels of a disk around
it. A point mostly surrounded by the inside joins the inside, a point mostly
surrounded by the outside leaves it: the notch **a** is filled and the spike
**b** shrinks. The image plays no part.

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/majority_vote.svg" target="_blank">
       <img src="../../_static/majority_vote.svg" alt="Majority vote in a disk"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>


The two cycles
~~~~~~~~~~~~~~

Cycle 1 moves the contour with the data speed, computed from the image; cycle 2
smooths it with the smoothing speed, which only depends on the contour. The two
cycles alternate. They stop when the contour no longer moves, or when the
iteration limit is reached.

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/active_contour_cycles.svg" target="_blank">
       <img src="../../_static/active_contour_cycles.svg" alt="The two cycles of the algorithm and their stopping conditions"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>



References
----------

Yonggang Shi and William C. Karl,
*A Real-Time Algorithm for the Approximation of Level-Set-Based Curve Evolution*,
IEEE Transactions on Image Processing, 17(5):645–656, 2008.

Tony F. Chan and Luminita A. Vese,
*Active Contours Without Edges*,
IEEE Transactions on Image Processing, 10(2):266–277, 2001.


Active Contours
---------------

.. doxygenfile:: contour_data.hpp

.. doxygenfile:: contour_types.hpp

.. doxygenfile:: active_contour.hpp

.. doxygenfile:: active_contour_types.hpp

.. doxygenfile:: majority_internal_speed.hpp

.. doxygenfile:: contour_diagnostics.hpp


Speed Models
------------

.. doxygenfile:: speed_model_types.hpp

.. doxygenfile:: speed_model.hpp

.. doxygenfile:: region_gray_speed_model.hpp

.. doxygenfile:: region_color_speed_model.hpp


Contour Initialization
----------------------

.. doxygenfile:: boundary_factory.hpp
