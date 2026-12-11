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

The active contour follows the fast two-cycle algorithm of Shi and Karl: the
level-set function is not computed by solving a partial differential equation,
it is approximated by a few integer values and two lists of pixels, which keeps
the evolution fast enough for real-time video.

The level set as two lists
~~~~~~~~~~~~~~~~~~~~~~~~~~

Each pixel of the grid holds a value φ among −3, −1, +1 and +3. The contour lies
between the inner boundary Lin (φ = −1) and the outer boundary Lout (φ = +1),
which are the only pixels stored in lists.

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/level_set_lists.svg" target="_blank">
       <img src="../../_static/level_set_lists.svg" alt="The contour as two lists of pixels"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>


Moving the contour
~~~~~~~~~~~~~~~~~~

The contour moves by one pixel with two half steps. The *switch in* moves the
points of Lout whose speed is positive into Lin; the *switch out* moves the
points of Lin whose speed is negative into Lout. After each half step, the
points that are no longer next to the other side of the contour are removed
from their list.

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/level_set_switch.svg" target="_blank">
       <img src="../../_static/level_set_switch.svg" alt="One half step: switch in, then elimination of redundant points"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>


The two cycles
~~~~~~~~~~~~~~

Cycle 1 moves the contour with a speed computed from the image; cycle 2 smooths
it with a speed that only depends on the contour. They alternate until the
lists converge or the contour stops moving.

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/active_contour_cycles.svg" target="_blank">
       <img src="../../_static/active_contour_cycles.svg" alt="The two cycles of the algorithm and their stopping conditions"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>


Smoothing speed
~~~~~~~~~~~~~~~

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/majority_vote.svg" target="_blank">
       <img src="../../_static/majority_vote.svg" alt="Majority vote in a disk"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>


Data speed
~~~~~~~~~~

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/chan_vese_speed.svg" target="_blank">
       <img src="../../_static/chan_vese_speed.svg" alt="The Chan–Vese region speed"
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
