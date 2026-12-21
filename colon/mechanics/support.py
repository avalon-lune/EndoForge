# SPDX-License-Identifier: Apache-2.0
"""Ritz fields, posterior force balance and a symmetric prestress reconstruction."""

import numpy as np


def ritz_basis(points_mm, modes):
    """Evaluate Gaussian windows times affine fields, plus spatial derivatives.

    Each mode row contains center (3), widths (3), bias (1) and coefficients
    (3) of the coordinates normalized by those widths. The posterior taper
    is the reference model's smooth transition from z = -124 to -75 mm.
    """
    x, params = np.asarray(points_mm, float), np.asarray(modes, float)
    if x.ndim != 2 or x.shape[1] != 3 or params.ndim != 2 or params.shape[1] != 10:
        raise ValueError("Expected points (m, 3) and mode descriptions (n, 10)")
    if not np.isfinite(x).all() or not np.isfinite(params).all() or np.any(params[:, 3:6] <= 0):
        raise ValueError("Finite mode data and positive widths are required")
    center, width, bias, slope = np.split(params, [3, 6, 7], axis=1)
    q = (x[:, None] - center) / width
    affine = bias.ravel() + (q * slope).sum(axis=-1)
    window = np.exp(-0.5 * np.square(q).sum(axis=-1))
    value = affine * window
    grad = (slope * window[..., None] - q * value[..., None]) / width
    t = np.clip((x[:, 2:3] + 124) / 49, 0, 1)
    fade = 6*t**5 - 15*t**4 + 10*t**3
    grad *= fade[..., None]
    grad[..., 2] += (30 / 49) * t**2 * (1 - t)**2 * value
    return fade * value, grad


def balance_bed(points_mm, normal_z, volumes_mm3, load_n, centroid_xy_mm):
    """Return a vertical force in N at each candidate posterior support site.

    Fit a depth and orientation prior by exponential tilting. The total load
    and horizontal center of pressure are prescribed. A zero volume marks a
    site excluded from support. Supply a centroid inside the support hull.
    """
    x = np.asarray(points_mm, float)
    nz, vol = np.asarray(normal_z, float), np.asarray(volumes_mm3, float)
    target = np.asarray(centroid_xy_mm, float)
    if (x.ndim != 2 or x.shape[1] != 3 or nz.shape != (len(x),)
            or vol.shape != nz.shape or target.shape != (2,)):
        raise ValueError("Expected points (n, 3), two site vectors and an (x, y) centroid")
    if (not all(np.isfinite(a).all() for a in (x, nz, vol, load_n, target))
            or np.any(vol < 0) or load_n <= 0):
        raise ValueError("Expected finite data, nonnegative volumes and positive load")
    eligible = (nz < 0) & (vol > 0)
    xy = x[eligible, :2] - target
    if len(xy) < 3 or np.linalg.matrix_rank(xy - xy.mean(axis=0)) < 2:
        raise ValueError("At least three non-collinear posterior sites are needed")
    xy /= np.ptp(xy, axis=0)
    log_prior = np.log(vol[eligible]) + 1.5*np.log(-nz[eligible]) - x[eligible, 2]/50
    tilt = np.zeros(2)
    for _ in range(80):
        logits = log_prior + xy @ tilt
        weights = np.exp(logits - logits.max())
        weights /= weights.sum()
        error = weights @ xy
        if np.max(np.abs(error)) < 1e-13:
            result = np.zeros_like(vol)
            result[eligible] = load_n * weights
            return result
        # The Hessian of log(sum(exp(logits))) is the weighted covariance.
        deviations = xy - error
        hessian = (deviations.T * weights) @ deviations
        try:
            direction = np.linalg.solve(hessian, error)
        except np.linalg.LinAlgError as exc:
            raise ArithmeticError("Support centroid is unreachable") from exc
        tilt -= direction / max(1.0, np.max(abs(xy @ direction)))
    raise ArithmeticError("Support centroid did not converge inside the posterior hull")


def prestress(gradients, volumes_mm3, loads_n):
    """Minimum volume-weighted Frobenius norm stress balancing modal loads.

    For e samples and m scalar modes, pass basis gradients (e, m, 3), positive
    volumes (e,) and loads (m, 3). Return symmetric stress (e, 3, 3) in N/mm²,
    reconstructed loads (m, 3) in N and geometric stiffness (m, m) in N/mm.
    """
    g, volume, loads = (np.asarray(v, float) for v in (gradients, volumes_mm3, loads_n))
    if (g.ndim != 3 or g.shape[-1] != 3 or not g.size or volume.shape != (len(g),)
            or loads.shape != g.shape[1:] or np.any(volume <= 0)
            or not all(np.isfinite(v).all() for v in (g, volume, loads))):
        raise ValueError("Invalid gradients, integration volumes or modal loads")
    # If D(S) = sum_e V_e G_e S_e, its weighted adjoint on symmetric tensors
    # is sym(G_e^T L). Form D D* in Cartesian components without Voigt packing.
    products = np.einsum("e,emi,enj->minj", volume, g, g, optimize=True)
    dot = np.trace(products, axis1=1, axis2=3)
    direct = np.einsum("mn,ij->minj", dot, np.eye(3))
    gram = 0.5 * (direct + products.swapaxes(1, 3))
    dual = np.linalg.lstsq(gram.reshape(loads.size, loads.size), loads.ravel(), rcond=None)[0]
    raw = g.swapaxes(1, 2) @ dual.reshape(loads.shape)
    stress = (raw + raw.swapaxes(1, 2)) / 2
    weighted = (g @ stress) * volume[:, None, None]
    reconstructed = weighted.sum(axis=0)
    if not np.allclose(reconstructed, loads, rtol=1e-9, atol=5e-12):
        raise ArithmeticError("This basis cannot carry the requested load with symmetric stress")
    geometric = (weighted @ g.swapaxes(1, 2)).sum(axis=0)
    return stress, reconstructed, geometric


def bearing_force(offset_mm, initial_gap_mm, stiffness_n_mm, *, radius_mm=2.2, film_mm=0.65):
    """Upper-surface reaction at a compression-only pair. Apply its negative below.

    The displacement offset is upper minus lower, measured from the loaded
    reference. The reference centers are separated along positive z.
    """
    offset = np.array(offset_mm, dtype=float, copy=True)
    if (offset.shape != (3,) or not np.isfinite(offset).all()
            or not np.isfinite([initial_gap_mm, stiffness_n_mm, radius_mm, film_mm]).all()
            or min(stiffness_n_mm, initial_gap_mm, film_mm) < 0 or radius_mm <= 0):
        raise ValueError("Invalid bearing geometry or stiffness")
    offset[2] += 2 * radius_mm + initial_gap_mm
    length = np.linalg.norm(offset)
    if length < 1e-10:
        raise ArithmeticError("Coincident bearing centers")
    compression = max(0.0, 2*radius_mm + film_mm - length)
    return (stiffness_n_mm * compression / length) * offset
